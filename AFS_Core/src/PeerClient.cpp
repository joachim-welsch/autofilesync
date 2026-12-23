/*
 * Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of AFS_Core, the synchronisation engine of AutoFileSync.
 *
 * AutoFileSync is free software: you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version.
 *
 * AutoFileSync is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along with
 * AutoFileSync. If not, see <https://www.gnu.org/licenses/>.
 */
module;
#include <string_view>
#include <tuple>
#include <format>
#include "AfsCommon.h"
#include <boost/property_tree/ptree.hpp>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include <ctime>
module afs_core.peer_client;
import afs_core.config;
import afs_core.device_identity;
import afs_core.device_link;
import afs_core.device_pairing;
import afs_core.peer_channel;
import afs_core.peer_protocol;
import afs_core.ssh_unreachable;
import afs_core.synchronize;
import afs_core.transfer_limit;
import utilities.file_time;
import utilities.filesystem_util;
import utilities.logging;
import utilities.str_util;
import utilities.translation;
import utilities.file_operation;

namespace AFS_Core {

namespace peer {

namespace {

namespace fs = std::filesystem;
namespace pt = boost::property_tree;
using peer_protocol::json_string;
using Reason = fsu::FileInfoResult;

constexpr size_t BLOCK = 64 * 1024;
constexpr size_t IDLE_CHANNELS = 4;                    // [PeerClient.md#pool]
constexpr std::chrono::seconds RETRY_AFTER{10};        // [PeerClient.md#away]
constexpr std::chrono::milliseconds SEARCH_TIME{1200}; // [PeerClient.md#Search]
constexpr std::chrono::milliseconds MORE_ANSWERS_TIME{250};
constexpr std::chrono::milliseconds RELAY_POLL_TIME{
    100}; // [PeerClient.md#relayed-answers]
constexpr std::string_view DISCOVER =
    "AFS-DISCOVER 1 "; // [DeviceLink.md#discovery]
constexpr std::string_view HERE = "AFS-HERE 1 ";
constexpr std::string_view PAIRING_ASKED =
    "AFS-PAIRING 1"; // [DeviceLink.md#pairing-discovery]
constexpr std::string_view PAIRING_HERE = "AFS-PAIRING-HERE 1 ";

struct Broken {
}; // [PeerClient.md#Broken] the connection failed, as opposed to the computer refusing

struct Place {
  std::string address;
  uint16_t port = 0;
  bool operator==(const Place &) const = default;
};

struct State {
  std::mutex mutex;
  fs::path identity_dir;
  std::optional<DeviceIdentity> identity;
  Search search;
  std::map<std::string, Place> places; // [PeerClient.md#addresses]
  std::map<std::string, std::vector<std::unique_ptr<PeerChannel>>>
      idle; // [PeerClient.md#pool]
  std::map<std::string, std::chrono::steady_clock::time_point>
      away; // [PeerClient.md#away]
};

State &state()
{
  static State instance;
  return instance;
}

DeviceIdentity identity() // [PeerClient.md#identity]
{
  State &s = state();
  std::lock_guard<std::mutex> lock(s.mutex);
  if (!s.identity)
    s.identity = DeviceIdentity::load_or_create(
        s.identity_dir.empty() ? DeviceLink::default_dir() : s.identity_dir);
  if (!s.identity)
    throw SshUnreachable(
        translation::translate_utf8("computer_identity_missing"));
  return *s.identity;
}

Search search()
{
  State &s = state();
  std::lock_guard<std::mutex> lock(s.mutex);
  Search current = s.search;
  if (current.port == 0)
    current = {DeviceLink::DEFAULT_PORT, local_ipv4_broadcasts()};
  return current;
}

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket NO_SOCKET = INVALID_SOCKET;
void close_socket(Socket s) { closesocket(s); }
#else
using Socket = int;
constexpr Socket NO_SOCKET = -1;
void close_socket(Socket s) { ::close(s); }
#endif

using Answer = DiscoveryAnswer;

std::string
with_reply_port(const std::string &question) // [PeerClient.md#relayed-answers]
{
  const uint16_t port = DeviceLink::instance().reply_port();
  return port == 0 ? question : question + " " + std::to_string(port);
}

void ask(Socket s, const std::string &question)
{
  const Search where = search();
  for (const std::string &target : where.targets) {
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(where.port);
    if (inet_pton(AF_INET, target.c_str(), &to.sin_addr) == 1)
      sendto(s, question.data(), static_cast<int>(question.size()), 0,
             reinterpret_cast<sockaddr *>(&to), sizeof to);
  }
}

bool readable(Socket s, std::chrono::microseconds wait)
{
  fd_set set;
  FD_ZERO(&set);
  FD_SET(s, &set);
  const long long micros = std::max<long long>(wait.count(), 0);
  timeval time{static_cast<decltype(timeval::tv_sec)>(micros / 1000000),
               static_cast<decltype(timeval::tv_usec)>(micros % 1000000)};
  return select(static_cast<int>(s) + 1, &set, nullptr, nullptr, &time) > 0;
}

std::vector<Answer> answer_from(Socket s)
{
  char buffer[512];
  sockaddr_in from{};
  socklen_t length = sizeof from;
  const auto n = recvfrom(s, buffer, sizeof buffer, 0,
                          reinterpret_cast<sockaddr *>(&from), &length);
  char text[INET_ADDRSTRLEN] = {};
  if (n <= 0 || !inet_ntop(AF_INET, &from.sin_addr, text, sizeof text))
    return {};
  return {{text, std::string(buffer, static_cast<size_t>(n))}};
}

bool add_new(std::vector<Answer> &answers, const std::vector<Answer> &more)
{
  const size_t before = answers.size();
  for (const Answer &answer : more)
    if (std::ranges::find(answers, answer) == answers.end())
      answers.push_back(answer);
  return answers.size() > before;
}

std::vector<Answer> broadcast(const std::string &question,
                              bool first_only) // [PeerClient.md#Search]
{
#ifdef _WIN32
  WSADATA data;
  WSAStartup(MAKEWORD(2, 2), &data);
#endif
  std::vector<Answer> answers;
  const Socket s = socket(AF_INET, SOCK_DGRAM, 0);
  if (s == NO_SOCKET)
    return answers;
  const int on = 1;
  setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char *>(&on),
             sizeof on);
  const auto begun = std::chrono::system_clock::now();
  ask(s, with_reply_port(question));
  auto deadline = std::chrono::steady_clock::now() + SEARCH_TIME;
  while (std::chrono::steady_clock::now() < deadline &&
         !(first_only && !answers.empty())) {
    const auto left = std::chrono::duration_cast<std::chrono::microseconds>(
        deadline - std::chrono::steady_clock::now());
    const bool direct =
        readable(s, std::min<std::chrono::microseconds>(left, RELAY_POLL_TIME));
    if (add_new(answers, direct
                             ? answer_from(s)
                             : DeviceLink::instance().discovery_answers(
                                   begun))) // [PeerClient.md#relayed-answers]
      deadline =
          std::min(deadline, std::chrono::steady_clock::now() +
                                 MORE_ANSWERS_TIME); // [PeerClient.md#Search]
  }
  close_socket(s);
  return answers;
}

std::optional<Place> searched(const Device &device) // [PeerClient.md#addresses]
{
  const std::string expected =
      std::format("{}{} ", HERE, device.cert_fingerprint);
  for (const Answer &answer :
       broadcast(std::format("{}{}", DISCOVER, device.cert_fingerprint), true))
    if (answer.text.starts_with(expected) &&
        util::leading_port(answer.text.substr(expected.size())) != 0)
      return Place{answer.address,
                   util::leading_port(answer.text.substr(expected.size()))};
  return std::nullopt;
}

std::unique_ptr<PeerChannel> reached(const Device &device, const Place &place)
{
  if (place.address.empty() || place.port == 0)
    return nullptr;
  try {
    return PeerChannel::connect(identity(), place.address, place.port);
  } catch (const SshUnreachable &) {
    log_debug(translation::translate("computer_address_failed"),
              util::string_to_wstring(device.name + " " + place.address));
  }
  return nullptr;
}

[[noreturn]] void unreachable(const Device &device,
                              Reason reason = Reason::ServerUnreachable)
{
  throw SshUnreachable(translation::translate_utf8("computer_not_reachable") +
                           device.name,
                       reason);
}

std::unique_ptr<PeerChannel>
located(const Device &device) // [PeerClient.md#addresses]
{
  State &s = state();
  Place known{device.address, device.port};
  {
    std::lock_guard<std::mutex> lock(s.mutex);
    const auto away = s.away.find(device.id);
    if (away != s.away.end() &&
        std::chrono::steady_clock::now() - away->second < RETRY_AFTER)
      unreachable(device); // [PeerClient.md#away]
    if (const auto live = s.places.find(device.id); live != s.places.end())
      known = live->second;
  }
  auto channel = reached(device, known);
  if (!channel && known != Place{device.address, device.port})
    channel = reached(device, {device.address, device.port});
  if (!channel)
    if (const auto found = searched(device);
        found && (channel = reached(device, *found)))
      known = *found;
  std::lock_guard<std::mutex> lock(s.mutex);
  if (!channel) {
    s.away[device.id] = std::chrono::steady_clock::now();
    unreachable(device);
  }
  s.away.erase(device.id);
  s.places[device.id] = known;
  return channel;
}

std::string own_port_text()
{
  return std::to_string(DeviceLink::instance().reachable_port());
}

class Session { // [PeerClient.md#Session]
  std::string device_id_;
  std::unique_ptr<PeerChannel> channel_;
  std::string home_;
  bool fresh_ = false;
  bool broken_ = false;
  void open(const Device &device)
  {
    channel_ = located(device);
    fresh_ = true;
    if (channel_->peer_fingerprint() != device.cert_fingerprint) {
      broken_ = true;
      unreachable(device, Reason::ServerNotTrusted); // [PeerClient.md#trust]
    }
    send("{\"type\":\"files\",\"port\":" + own_port_text() + "}\n");
    const pt::ptree greeting = reply_tree();
    if (greeting.get<std::string>("type", "") != "files") {
      broken_ = true;
      throw SshUnreachable(
          translation::translate_utf8("computer_refused") + device.name,
          Reason::AuthenticationFailed); // [PeerClient.md#trust]
    }
    home_ = greeting.get<std::string>("home", "/");
  }

public:
  Session(const Device &device, bool pooled_allowed) : device_id_(device.id)
  {
    State &s = state();
    if (pooled_allowed) {
      std::lock_guard<std::mutex> lock(s.mutex);
      auto &idle = s.idle[device_id_];
      if (!idle.empty()) {
        channel_ = std::move(idle.back());
        idle.pop_back();
      }
    }
    if (!channel_)
      open(device);
  }
  ~Session()
  {
    State &s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    auto &idle = s.idle[device_id_];
    if (!broken_ && channel_ && idle.size() < IDLE_CHANNELS)
      idle.push_back(std::move(channel_));
  }
  Session(const Session &) = delete;
  Session &operator=(const Session &) = delete;
  bool fresh() const { return fresh_; }
  const std::string &home() const { return home_; }
  PeerChannel &channel() { return *channel_; }
  void drop() { broken_ = true; }
  [[noreturn]] void fail()
  {
    broken_ = true;
    throw Broken{};
  }
  void send(const std::string &line)
  {
    if (!channel_->write(line))
      fail();
  }
  pt::ptree reply_tree()
  {
    std::string line;
    if (!channel_->read_line(line))
      fail();
    const auto tree = peer_protocol::parse(line);
    if (!tree)
      fail();
    return *tree;
  }
  pt::ptree granted() // [PeerClient.md#refusals]
  {
    const pt::ptree tree = reply_tree();
    if (tree.get<std::string>("ok", "false") != "true")
      throw RemoteFailure(
          peer_protocol::reason_named(tree.get<std::string>("reason", "")),
          tree.get<std::string>("message", ""));
    return tree;
  }
};

Device device_of(const SshAccount &account)
{
  const auto device = Config::instance().find_device(account.name());
  if (!device || !device->computer())
    throw SshUnreachable(translation::translate_utf8("computer_not_paired") +
                             account.name(),
                         Reason::AuthenticationFailed);
  return *device;
}

template <typename Action>
auto with_session(const SshAccount &account,
                  Action action) // [PeerClient.md#retry]
{
  const Device device = device_of(account);
  for (const bool pooled_allowed : {true, false}) {
    Session session(device, pooled_allowed);
    try {
      return action(session);
    } catch (const Broken &) {
      if (session.fresh() || !pooled_allowed)
        break;
    }
  }
  throw SshUnreachable(translation::translate_utf8("computer_connection_lost") +
                           device.name,
                       Reason::ConnectionLost);
}

std::string path_request(const char *op, const std::string &path)
{
  return std::string("{\"op\":\"") + op + "\",\"path\":" + json_string(path) +
         "}\n";
}

Entry entry_of(const pt::ptree &tree)
{
  return {tree.get<std::string>("name", ""),
          tree.get<std::string>("dir", "false") == "true",
          tree.get<uint64_t>("size", 0),
          static_cast<std::time_t>(tree.get<long long>("mtime", 0))};
}

CopyResult received(Session &session, const fs::path &local_file,
                    std::time_t mtime) // [PeerClient.md#download]
{
  std::ofstream out(local_file, std::ios::binary);
  if (!out.is_open()) {
    session.drop();
    throw RemoteFailure(
        fsu::reason_for_create_failure(fsu::last_stream_error(), local_file),
        util::wstring_to_string(
            translation::translate("local_file_open_error")) +
            local_file.string());
  }
  std::string bytes;
  uint64_t total = 0;
  PeerFrame frame = PeerFrame::Data;
  while ((frame = session.channel().read_frame(bytes)) == PeerFrame::Data) {
    if (Synchronize::stopping() ||
        !out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()))) {
      session
          .drop(); // [PeerClient.md#download] the rest of the file is not read
      if (Synchronize::stopping())
        return CopyResult::Stopped;
      throw RemoteFailure(
          fsu::reason_for_write_failure(fsu::last_stream_error()),
          local_file.string());
    }
    total += bytes.size();
    Synchronize::report_copied_bytes(total);
    transfer_limit::pace(total);
  }
  if (frame == PeerFrame::Broken)
    session.fail();
  if (frame == PeerFrame::Aborted)
    throw RemoteFailure(Reason::ErrorReadFileInfo, local_file.string());
  out.close();
  std::error_code ec;
  fs::last_write_time(local_file, file_time::to_file_time(mtime), ec);
  return CopyResult::OK;
}

CopyResult sent(Session &session, std::ifstream &in) // [PeerClient.md#upload]
{
  std::vector<char> block(BLOCK);
  uint64_t total = 0;
  while (in.read(block.data(), static_cast<std::streamsize>(block.size())) ||
         in.gcount() > 0) {
    if (Synchronize::stopping()) {
      std::ignore = session.channel().end_frames(true);
      session.reply_tree();
      return CopyResult::Stopped;
    }
    if (!session.channel().write_frame(
            std::string_view(block.data(), static_cast<size_t>(in.gcount()))))
      session.fail();
    total += static_cast<uint64_t>(in.gcount());
    Synchronize::report_copied_bytes(total);
    transfer_limit::pace(total);
  }
  if (!session.channel().end_frames(in.bad()))
    session.fail();
  session.granted();
  return CopyResult::OK;
}

PairResult refusal_of(const std::string &reason)
{
  if (reason == "token_invalid")
    return PairResult::WrongCode;
  if (reason == "pairing_closed")
    return PairResult::Closed;
  return reason == "same_computer" ? PairResult::SameComputer
                                   : PairResult::Failed;
}

PairOutcome
paired_at(const std::string &code,
          const PairingComputer &computer) // [PeerClient.md#pair_with]
{
  const DeviceIdentity own = identity();
  std::unique_ptr<PeerChannel> channel;
  try {
    channel = PeerChannel::connect(own, computer.address, computer.port);
  } catch (const SshUnreachable &) {
    return {PairResult::NotFound, std::nullopt};
  }
  const std::string server = channel->peer_fingerprint();
  if (server == own.fingerprint())
    return {PairResult::SameComputer, std::nullopt};
  const std::string request =
      "{\"type\":\"pairComputer\",\"proof\":" +
      json_string(
          pairing_proof(code, PairingRole::Client, own.fingerprint(), server)) +
      ",\"device\":{\"name\":" + json_string(pc_name()) +
      ",\"port\":" + own_port_text() +
      "},\"appVersion\":" + json_string(peer_protocol::VERSION) + "}\n";
  std::string line;
  if (!channel->write(request) || !channel->read_line(line))
    return {PairResult::Failed, std::nullopt};
  const auto reply = peer_protocol::parse(line);
  if (!reply || reply->get<std::string>("type", "") != "paired")
    return {refusal_of(reply ? reply->get<std::string>("reason", "")
                             : std::string()),
            std::nullopt};
  if (reply->get<std::string>("proof", "") !=
      pairing_proof(code, PairingRole::Server, own.fingerprint(), server))
    return {
        PairResult::WrongCode,
        std::
            nullopt}; // [PeerClient.md#pair_with] an answer from somebody who does not know the code
  Device device;
  device.id = computer_id(server);
  device.name = reply->get<std::string>("pc.name", computer.name);
  device.cert_fingerprint = server;
  device.kind = DeviceKind::Computer;
  device.address = computer.address;
  device.port = computer.port;
  if (!valid_device_id(device.id) || !valid_device_name(device.name))
    return {PairResult::Failed, std::nullopt};
  return {PairResult::Paired, device};
}

void remember(const Device &device)
{
  Config &config = Config::instance();
  if (config.find_device(device.id))
    config.update_device(device);
  else
    config.add(device);
  forget(device.id);
  log_info(translation::translate("computer_paired",
                                  {util::string_to_wstring(device.name),
                                   util::string_to_wstring(device.address)}));
}

} // namespace

void use_identity_dir(const fs::path &dir) // [PeerClient.md#identity]
{
  State &s = state();
  std::lock_guard<std::mutex> lock(s.mutex);
  s.identity_dir = dir;
  s.identity.reset();
  s.idle.clear();
}

void use_search(const Search &search)
{
  State &s = state();
  std::lock_guard<std::mutex> lock(s.mutex);
  s.search = search;
}

void note_address(const std::string &device_id, const std::string &address,
                  uint16_t port) // [PeerClient.md#addresses]
{
  if (address.empty() || port == 0)
    return;
  State &s = state();
  std::lock_guard<std::mutex> lock(s.mutex);
  s.places[device_id] = {address, port};
  s.away.erase(device_id);
}

void forget(const std::string &device_id) // [PeerClient.md#pool]
{
  State &s = state();
  std::lock_guard<std::mutex> lock(s.mutex);
  s.idle.erase(device_id);
  s.places.erase(device_id);
  s.away.erase(device_id);
}

std::optional<Entry> stat(const SshAccount &account, const std::string &path)
{
  return with_session(account, [&](Session &session) -> std::optional<Entry> {
    session.send(path_request("stat", path));
    const pt::ptree reply = session.granted();
    if (reply.get<std::string>("exists", "false") != "true")
      return std::nullopt;
    Entry entry = entry_of(reply);
    entry.name = fs::path(path).filename().string();
    return entry;
  });
}

std::vector<Entry> list(const SshAccount &account,
                        const std::string &path) // [PeerClient.md#list]
{
  return with_session(account, [&](Session &session) {
    session.send(path_request("list", path));
    const auto count = session.granted().get<size_t>("count", 0);
    std::vector<Entry> entries;
    std::string line;
    for (size_t i = 0; i < count; ++i) {
      if (!session.channel().read_line(line))
        session.fail();
      const auto tree = peer_protocol::parse(line);
      if (tree && fsu::plain_entry_name(tree->get<std::string>("name", "")))
        entries.push_back(entry_of(*tree));
      else
        log_error(translation::translate("remote_entry_name_rejected"),
                  util::string_to_wstring(path), util::string_to_wstring(line));
    }
    return entries;
  });
}

void make_directory(const SshAccount &account, const std::string &path)
{
  with_session(account, [&](Session &session) {
    session.send(path_request("mkdir", path));
    session.granted();
    return true;
  });
}

void remove(const SshAccount &account, const std::string &path)
{
  with_session(account, [&](Session &session) {
    session.send(path_request("remove", path));
    session.granted();
    return true;
  });
}

void move(const SshAccount &account, const std::string &from,
          const std::string &to)
{
  with_session(account, [&](Session &session) {
    session.send("{\"op\":\"move\",\"from\":" + json_string(from) +
                 ",\"to\":" + json_string(to) + "}\n");
    session.granted();
    return true;
  });
}

CopyResult download(const SshAccount &account, const std::string &path,
                    const fs::path &local_file) // [PeerClient.md#download]
{
  return with_session(account, [&](Session &session) {
    session.send(path_request("get", path));
    const pt::ptree reply = session.granted();
    return received(session, local_file,
                    static_cast<std::time_t>(reply.get<long long>("mtime", 0)));
  });
}

CopyResult upload(const fs::path &local_file, const SshAccount &account,
                  const std::string &path) // [PeerClient.md#upload]
{
  std::error_code ec;
  const auto size = fs::file_size(local_file, ec);
  const auto modified = fs::last_write_time(local_file, ec);
  return with_session(account, [&](Session &session) {
    std::ifstream in(local_file, std::ios::binary);
    if (ec || !in.is_open())
      throw RemoteFailure(
          fsu::reason_for_failure(ec ? ec : fsu::last_stream_error()),
          util::wstring_to_string(
              translation::translate("local_file_open_error")) +
              local_file.string());
    session.send(std::format(R"({{"op":"put","path":{},"size":{},"mtime":{}}})"
                             "\n",
                             json_string(path), size,
                             file_time::to_time_t(modified)));
    session.granted();
    return sent(session, in);
  });
}

std::string home(const SshAccount &account) // [PeerClient.md#home]
{
  const Device device = device_of(account);
  Session session(device, false);
  return session.home();
}

std::vector<PairingComputer>
find_pairing_computers() // [PeerClient.md#find_pairing_computers]
{
  std::vector<PairingComputer> computers;
  const size_t prefix = PAIRING_HERE.size();
  for (const Answer &answer : broadcast(std::string(PAIRING_ASKED), false)) {
    if (!answer.text.starts_with(PAIRING_HERE))
      continue;
    const size_t blank = answer.text.find(' ', prefix);
    const PairingComputer computer{
        answer.address,
        util::leading_port(answer.text.substr(prefix, blank - prefix)),
        blank == std::string::npos ? std::string()
                                   : answer.text.substr(blank + 1)};
    const bool known =
        std::ranges::any_of(computers, [&](const PairingComputer &other) {
          return other.address == computer.address &&
                 other.port == computer.port;
        });
    if (computer.port != 0 && !known)
      computers.push_back(computer);
  }
  return computers;
}

PairOutcome pair_with(const std::string &typed_code, const std::string &address,
                      uint16_t port) // [PeerClient.md#pair_with]
{
  const std::string code = normalized_code(typed_code);
  std::vector<PairingComputer> computers;
  const size_t colon = address.rfind(
      ':'); // [PeerClient.md#pair_with] "host:port" as the other dialog shows it
  const uint16_t named_port =
      colon == std::string::npos
          ? 0
          : util::leading_port(address.substr(colon + 1));
  if (!address.empty())
    computers.push_back({address.substr(0, colon),
                         named_port ? named_port
                         : port     ? port
                                    : DeviceLink::DEFAULT_PORT,
                         {}});
  else
    computers = find_pairing_computers();
  PairOutcome outcome{computers.empty() ? PairResult::NotFound
                                        : PairResult::Failed,
                      std::nullopt};
  try {
    for (const PairingComputer &computer : computers) {
      const PairOutcome tried = paired_at(code, computer);
      if (tried.result != PairResult::SameComputer ||
          outcome.result == PairResult::Failed) // [PeerClient.md#own-answer]
        outcome = tried;
      if (outcome.result == PairResult::Paired)
        break;
    }
  } catch (const SshUnreachable &) {
    return {PairResult::Failed, std::nullopt};
  }
  if (outcome.device)
    remember(*outcome.device);
  return outcome;
}

} // namespace peer

} // namespace AFS_Core

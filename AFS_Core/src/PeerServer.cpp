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
#include <format>
#include "AfsCommon.h"
#include <boost/property_tree/ptree.hpp>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
module afs_core.peer_server;
import afs_core.peer_protocol;
import afs_core.sync_item;
import utilities.file_time;
import utilities.filesystem_util;
import utilities.str_util;
import utilities.file_operation;

namespace AFS_Core {

namespace peer_server {

namespace {

namespace fs = std::filesystem;
using peer_protocol::json_string;
using peer_protocol::refusal_line;
using Reason = fsu::FileInfoResult;

constexpr std::chrono::seconds IDLE_LIMIT{120}; // [PeerServer.md#serve]
constexpr std::chrono::seconds POLL{1};
constexpr size_t BLOCK = 64 * 1024;
constexpr const char *OK_LINE = "{\"ok\":true}\n";

struct Refusal { // [PeerServer.md#refusals]
  Reason reason;
  std::string message;
};

struct Listed {
  std::string name;
  bool is_directory = false;
  uint64_t size = 0;
  std::time_t mtime = 0;
};

std::string utf8(const fs::path &path)
{
  const std::u8string text = path.generic_u8string();
  return std::string(text.begin(), text.end());
}

fs::path from_utf8(const std::string &text)
{
  return fs::path(std::u8string(text.begin(), text.end()));
}

fs::path required(const std::string &remote)
{
  const auto path = local_path(remote);
  if (!path)
    throw Refusal{Reason::InvalidFileName, remote};
  return *path;
}

std::string entry_json(const Listed &entry)
{
  return std::format(R"({{"name":{},"dir":{},"size":{},"mtime":{}}})"
                     "\n",
                     json_string(entry.name), entry.is_directory, entry.size,
                     entry.mtime);
}

std::optional<Listed>
described(const fs::path &path,
          const std::string &name) // [PeerServer.md#links]
{
  std::error_code ec;
  const fs::file_status status = fs::status(path, ec);
  const bool directory = fs::is_directory(status);
  if (ec || (!directory && !fs::is_regular_file(status)) ||
      (directory && fs::is_symlink(fs::symlink_status(path, ec))))
    return std::nullopt;
  Listed entry{name, directory, 0, 0};
  entry.size = directory ? 0 : fs::file_size(path, ec);
  const auto modified = fs::last_write_time(path, ec);
  entry.mtime = ec ? 0 : file_time::to_time_t(modified);
  return entry;
}

#ifdef _WIN32
std::vector<Listed> drives() // [PeerServer.md#paths]
{
  std::vector<Listed> found;
  const DWORD mask = GetLogicalDrives();
  for (char letter = 'A'; letter <= 'Z'; ++letter)
    if (mask & (1u << (letter - 'A')))
      found.push_back({std::string(1, letter) + ":", true, 0, 0});
  return found;
}
#endif

bool drive_list(const std::string &remote)
{
#ifdef _WIN32
  return remote == "/";
#else
  static_cast<void>(remote);
  return false;
#endif
}

std::vector<Listed> listed(const std::string &remote)
{
#ifdef _WIN32
  if (drive_list(remote))
    return drives();
#endif
  const fs::path directory = required(remote);
  std::error_code ec;
  fs::directory_iterator it(directory, ec);
  if (ec)
    throw Refusal{ec == std::errc::no_such_file_or_directory
                      ? Reason::DirectoryNotExist
                      : fsu::reason_for_failure(ec),
                  utf8(directory)};
  std::vector<Listed> entries;
  for (; !ec && it != fs::directory_iterator(); it.increment(ec))
    if (const auto entry = described(it->path(), utf8(it->path().filename())))
      entries.push_back(*entry);
  if (ec)
    throw Refusal{fsu::reason_for_failure(ec), utf8(directory)};
  return entries;
}

std::string list_reply(const std::string &remote) // [PeerServer.md#list]
{
  const std::vector<Listed> entries = listed(remote);
  std::string reply = std::format(R"({{"ok":true,"count":{}}})"
                                  "\n",
                                  entries.size());
  for (const Listed &entry : entries)
    reply += entry_json(entry);
  return reply;
}

std::string stat_reply(const std::string &remote)
{
  constexpr const char *ABSENT = "{\"ok\":true,\"exists\":false}\n";
  if (drive_list(remote))
    return "{\"ok\":true,\"exists\":true,\"dir\":true,\"size\":0,\"mtime\":0}"
           "\n";
  const fs::path path = required(remote);
  std::error_code ec;
  const fs::file_status status = fs::status(path, ec);
  if (status.type() == fs::file_type::not_found)
    return ABSENT;
  if (ec)
    throw Refusal{fsu::reason_for_failure(ec), utf8(path)};
  const auto entry = described(path, utf8(path.filename()));
  if (!entry)
    return ABSENT;
  return std::format(
      R"({{"ok":true,"exists":true,"dir":{},"size":{},"mtime":{}}})"
      "\n",
      entry->is_directory, entry->size, entry->mtime);
}

std::string mkdir_reply(const std::string &remote)
{
  const fs::path path = required(remote);
  std::error_code ec;
  const Reason refusal = fsu::create_directory_refusal(path, ec);
  if (refusal != Reason::OK)
    throw Refusal{refusal, utf8(path)};
  return OK_LINE;
}

std::string remove_reply(const std::string &remote) // [PeerServer.md#remove]
{
  const fs::path path = required(remote);
  std::error_code ec;
  fs::remove(path, ec);
  if (ec)
    throw Refusal{fsu::reason_for_write_failure(ec), utf8(path)};
  return OK_LINE;
}

std::string move_reply(const std::string &from,
                       const std::string &to) // [PeerServer.md#move]
{
  const fs::path source = required(from);
  const fs::path target = required(to);
  std::error_code ec;
  if (fs::exists(fs::symlink_status(target, ec)))
    throw Refusal{Reason::ErrorWriteFileInfo, utf8(target)};
  fs::rename(source, target, ec);
  if (ec)
    throw Refusal{fsu::reason_for_write_failure(ec), utf8(source)};
  return OK_LINE;
}

bool send_file(PeerChannel &channel,
               const std::string &remote) // [PeerServer.md#get]
{
  const fs::path path = required(remote);
  const auto entry = described(path, {});
  std::ifstream in(path, std::ios::binary);
  if (!entry || entry->is_directory || !in.is_open())
    throw Refusal{entry && !entry->is_directory
                      ? fsu::reason_for_failure(fsu::last_stream_error())
                      : Reason::FileNotExist,
                  utf8(path)};
  if (!channel.write(std::format(R"({{"ok":true,"size":{},"mtime":{}}})"
                                 "\n",
                                 entry->size, entry->mtime)))
    return false;
  std::vector<char> block(BLOCK);
  while (in.read(block.data(), static_cast<std::streamsize>(block.size())) ||
         in.gcount() > 0)
    if (!channel.write_frame(
            std::string_view(block.data(), static_cast<size_t>(in.gcount()))))
      return false;
  return channel.end_frames(in.bad());
}

class PartFile { // [PeerServer.md#put]
  fs::path final_;
  fs::path part_;
  std::ofstream out_;
  bool published_ = false;

public:
  explicit PartFile(const fs::path &final_path)
      : final_(final_path),
        part_(final_path.native() + fs::path(PART_SUFFIX).native()),
        out_(part_, std::ios::binary | std::ios::trunc)
  {
    if (!out_.is_open())
      throw Refusal{
          fsu::reason_for_create_failure(fsu::last_stream_error(), final_),
          utf8(final_)};
  }
  ~PartFile()
  {
    out_.close();
    std::error_code ec;
    if (!published_)
      fs::remove(part_, ec);
  }
  bool write(const std::string &bytes)
  {
    return static_cast<bool>(
        out_.write(bytes.data(), static_cast<std::streamsize>(bytes.size())));
  }
  void publish(std::time_t mtime)
  {
    out_.close();
    if (out_.fail())
      throw Refusal{fsu::reason_for_write_failure(fsu::last_stream_error()),
                    utf8(final_)};
    std::error_code ec;
    fs::last_write_time(part_, file_time::to_file_time(mtime), ec);
    if (ec)
      throw Refusal{Reason::CannotSetFileAttributes, utf8(final_)};
    fs::rename(part_, final_, ec);
    if (ec)
      throw Refusal{fsu::reason_for_write_failure(ec), utf8(final_)};
    published_ = true;
  }
};

void require_room(const fs::path &file, uint64_t size) // [PeerServer.md#put]
{
  const auto room = fsu::free_space(file.parent_path());
  if (room && *room < size)
    throw Refusal{Reason::DiskFull, utf8(file)};
}

bool receive_file(PeerChannel &channel, const std::string &remote,
                  uint64_t size, std::time_t mtime) // [PeerServer.md#put]
{
  const fs::path path = required(remote);
  require_room(path, size);
  PartFile part(path);
  if (!channel.write(OK_LINE))
    return false;
  std::optional<Refusal> failure;
  std::string bytes;
  PeerFrame frame = PeerFrame::Data;
  while ((frame = channel.read_frame(bytes)) == PeerFrame::Data)
    if (!failure && !part.write(bytes))
      failure = Refusal{
          fsu::reason_for_write_failure(fsu::last_stream_error()),
          utf8(path)}; // [PeerServer.md#put] the rest is read and dropped
  if (frame == PeerFrame::Broken)
    return false;
  if (frame == PeerFrame::Aborted)
    throw Refusal{Reason::UnknownError, "aborted"};
  if (failure)
    throw *failure;
  part.publish(mtime);
  return channel.write(OK_LINE);
}

bool answer(PeerChannel &channel,
            const std::string &line) // [PeerServer.md#requests]
{
  const auto request = peer_protocol::parse(line);
  const std::string op =
      request ? request->get<std::string>("op", "") : std::string();
  const std::string path =
      request ? request->get<std::string>("path", "") : std::string();
  try {
    if (op == "stat")
      return channel.write(stat_reply(path));
    if (op == "list")
      return channel.write(list_reply(path));
    if (op == "mkdir")
      return channel.write(mkdir_reply(path));
    if (op == "remove")
      return channel.write(remove_reply(path));
    if (op == "move")
      return channel.write(move_reply(request->get<std::string>("from", ""),
                                      request->get<std::string>("to", "")));
    if (op == "get")
      return send_file(channel, path);
    if (op == "put")
      return receive_file(
          channel, path, request->get<uint64_t>("size", 0),
          static_cast<std::time_t>(request->get<long long>("mtime", 0)));
  } catch (const Refusal &refusal) {
    return channel.write(refusal_line(refusal.reason, refusal.message));
  } catch (const std::exception &e) {
    return channel.write(refusal_line(Reason::UnknownError, e.what()));
  }
  return channel.write(refusal_line(Reason::UnknownError, "bad_request"));
}

} // namespace

std::optional<fs::path>
local_path(const std::string &remote) // [PeerServer.md#paths]
{
  if (remote.empty() || remote.front() != '/' ||
      remote.find('\0') != std::string::npos)
    return std::nullopt;
#ifdef _WIN32
  constexpr size_t DRIVE_LENGTH = 3;
  if (remote.size() < DRIVE_LENGTH || remote[2] != ':')
    return std::nullopt;
  const fs::path path =
      from_utf8(remote.size() == DRIVE_LENGTH ? remote.substr(1) + "/"
                                              : remote.substr(1));
#else
  const fs::path path = from_utf8(remote);
#endif
  const bool climbs = std::ranges::any_of(
      path, [](const fs::path &part) { return part == ".."; });
  return climbs ? std::nullopt : std::optional<fs::path>(path);
}

std::string remote_path(const fs::path &local)
{
  const std::string text = utf8(local);
  return text.starts_with('/') ? text : "/" + text;
}

std::string greeting() // [PeerServer.md#greeting]
{
#ifdef _WIN32
  const fs::path home = fsu::env_path("USERPROFILE").value_or(fs::path());
#else
  const fs::path home = fsu::home_dir();
#endif
  return "{\"type\":\"files\",\"version\":" +
         json_string(peer_protocol::VERSION) +
         ",\"home\":" + json_string(remote_path(home)) + "}\n";
}

void serve(PeerChannel &channel,
           const std::function<bool()> &wanted) // [PeerServer.md#serve]
{
  auto last_request = std::chrono::steady_clock::now();
  std::string line;
  while (wanted() &&
         std::chrono::steady_clock::now() - last_request < IDLE_LIMIT) {
    if (!channel.wait_readable(POLL))
      continue;
    if (!channel.read_line(line) || !wanted() || !answer(channel, line))
      return; // [PeerServer.md#serve] asked again: the request may have waited while the computer was unpaired
    last_request = std::chrono::steady_clock::now();
  }
}

} // namespace peer_server

} // namespace AFS_Core

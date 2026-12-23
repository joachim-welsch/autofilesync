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
#include "AfsCommon.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <openssl/evp.h>
#include <openssl/rand.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <unistd.h>
#endif
#include <functional>
#include <utility>
#include <cstdint>
#include <charconv>
#include <ctime>
#include <mutex>
#include <string>
#include <system_error>
#include <vector>
module afs_core.device_pairing;
import utilities.percent_encoding;
import utilities.str_util;
import utilities.filesystem_util;
import utilities.hex;

namespace AFS_Core {

namespace {

bool write_private(const std::filesystem::path &file,
                   const std::string &text) // [DevicePairing.md#files]
{
  std::error_code ec;
  std::filesystem::create_directories(file.parent_path(), ec);
  const std::filesystem::path temporary = file.string() + ".tmp";
  if (!fsu::write_private_file(temporary, text))
    return false;
  std::filesystem::rename(temporary, file, ec);
  return !ec;
}

} // namespace

void DevicePairing::set_dir(const std::filesystem::path &dir)
{
  std::lock_guard<std::mutex> lock(mutex_);
  dir_ = dir;
}

std::pair<std::string, std::time_t>
DevicePairing::read() const // [DevicePairing.md#files]
{
  if (dir_.empty())
    return {};
  std::ifstream in(token_file());
  std::string token;
  std::time_t expires = 0;
  if (!(in >> token >> expires) || std::time(nullptr) >= expires)
    return {};
  return {token, expires};
}

std::string DevicePairing::begin() // [DevicePairing.md#begin]
{
  std::lock_guard<std::mutex> lock(mutex_);
  const std::string token = random_hex(16);
  if (token.empty())
    return token; // [DevicePairing.md#random_hex]
  const std::time_t expires =
      std::time(nullptr) +
      std::chrono::duration_cast<std::chrono::seconds>(TOKEN_LIFETIME).count();
  failures_ = 0;
  write_private(token_file(), token + " " + std::to_string(expires) + "\n");
  return token;
}

void DevicePairing::end()
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (dir_.empty())
    return;
  std::error_code ec;
  std::filesystem::remove(token_file(), ec);
}

bool DevicePairing::open() const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return !read().first.empty();
}

bool DevicePairing::redeem(
    const std::string &token) // [DevicePairing.md#redeem]
{
  return redeem_if(
      [&](const std::string &expected) { return token == expected; });
}

bool DevicePairing::redeem_if(
    const std::function<bool(const std::string &token)>
        &matches) // [DevicePairing.md#redeem_if]
{
  std::lock_guard<std::mutex> lock(mutex_);
  const auto [expected, expires] = read();
  if (expected.empty())
    return false;
  std::error_code ec;
  if (!matches(expected)) {
    if (++failures_ >= FAILURE_LIMIT)
      std::filesystem::remove(token_file(), ec);
    return false;
  }
  std::filesystem::remove(token_file(), ec);
  return true;
}

std::string DevicePairing::token() const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return read().first;
}

std::time_t DevicePairing::expires() const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return read().second;
}

std::string random_hex(size_t bytes)
{
  std::vector<unsigned char> buffer(bytes);
  if (RAND_bytes(buffer.data(), static_cast<int>(buffer.size())) != 1)
    return {}; // [DevicePairing.md#random_hex]
  return hex::encoded(buffer);
}

namespace {
constexpr std::string_view CODE_ALPHABET =
    "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // [DevicePairing.md#pairing_code]
constexpr size_t CODE_LENGTH = 8;
constexpr size_t CODE_GROUP = 4;
constexpr int PROOF_ITERATIONS = 200000; // [DevicePairing.md#pairing_proof]
constexpr int PROOF_BYTES = 32;
} // namespace

std::string
pairing_code(const std::string &token) // [DevicePairing.md#pairing_code]
{
  constexpr size_t HEX_DIGITS = 10;
  constexpr int BITS_PER_CHARACTER = 5;
  if (token.size() < HEX_DIGITS)
    return {};
  uint64_t bits = 0;
  const char *const end = token.data() + HEX_DIGITS;
  if (const auto parsed = std::from_chars(token.data(), end, bits, 16);
      parsed.ec != std::errc() || parsed.ptr != end)
    return {}; // [DevicePairing.md#pairing_code]
  std::string code;
  for (size_t i = 0; i < CODE_LENGTH; ++i)
    code +=
        CODE_ALPHABET[(bits >> (BITS_PER_CHARACTER * (CODE_LENGTH - 1 - i))) &
                      0x1f];
  return code;
}

std::string
normalized_code(const std::string &typed) // [DevicePairing.md#normalized_code]
{
  std::string code;
  for (const unsigned char c : typed)
    if (std::isalnum(c))
      code += static_cast<char>(std::toupper(c));
  return code;
}

std::string grouped_code(const std::string &code)
{
  return code.size() > CODE_GROUP
             ? code.substr(0, CODE_GROUP) + "-" + code.substr(CODE_GROUP)
             : code;
}

std::string pairing_proof(
    const std::string &code, PairingRole role,
    const std::string &client_fingerprint,
    const std::string &server_fingerprint) // [DevicePairing.md#pairing_proof]
{
  const std::string salt =
      std::string("AFS-PAIR-1/") +
      (role == PairingRole::Client ? "client/" : "server/") +
      client_fingerprint + "/" + server_fingerprint;
  std::vector<unsigned char> proof(PROOF_BYTES);
  if (code.empty() ||
      PKCS5_PBKDF2_HMAC(code.data(), static_cast<int>(code.size()),
                        reinterpret_cast<const unsigned char *>(salt.data()),
                        static_cast<int>(salt.size()), PROOF_ITERATIONS,
                        EVP_sha256(), PROOF_BYTES, proof.data()) != 1)
    return {};
  return hex::encoded(proof);
}

std::string
qr_content(const PairingOffer &offer) // [DevicePairing.md#qr_content]
{
  return std::string(PAIRING_URL) +
         "#v=1&n=" + percent::encoded(offer.pc_name) +
         "&a=" + util::joined(offer.addresses, ",") +
         "&p=" + std::to_string(offer.port) + "&f=" + offer.fingerprint +
         "&t=" + offer.token + "&e=" + std::to_string(offer.expires);
}

std::string pc_name()
{
  char name[256] = {};
  if (gethostname(name, sizeof name) != 0 || name[0] == '\0')
    return "PC";
  name[sizeof name - 1] = '\0';
  return name;
}

#ifdef _WIN32

std::vector<std::string>
local_ipv4_addresses() // [DevicePairing.md#local_ipv4_addresses]
{
  std::vector<std::string> addresses;
  ULONG size = 16 * 1024;
  std::vector<unsigned char> buffer(size);
  auto *adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());
  if (GetAdaptersAddresses(AF_INET,
                           GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                               GAA_FLAG_SKIP_DNS_SERVER,
                           nullptr, adapters, &size) != NO_ERROR)
    return addresses;
  for (auto *adapter = adapters; adapter; adapter = adapter->Next) {
    if (adapter->OperStatus != IfOperStatusUp ||
        adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
      continue;
    for (auto *unicast = adapter->FirstUnicastAddress; unicast;
         unicast = unicast->Next) {
      char text[INET_ADDRSTRLEN] = {};
      const auto *in =
          reinterpret_cast<sockaddr_in *>(unicast->Address.lpSockaddr);
      if (inet_ntop(AF_INET, &in->sin_addr, text, sizeof text))
        addresses.emplace_back(text);
    }
  }
  return addresses;
}

std::vector<std::string>
local_ipv4_broadcasts() // [DevicePairing.md#local_ipv4_broadcasts]
{
  std::vector<std::string> broadcasts{"255.255.255.255"};
  ULONG size = 16 * 1024;
  std::vector<unsigned char> buffer(size);
  auto *adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());
  if (GetAdaptersAddresses(AF_INET,
                           GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                               GAA_FLAG_SKIP_DNS_SERVER,
                           nullptr, adapters, &size) != NO_ERROR)
    return broadcasts;
  for (auto *adapter = adapters; adapter; adapter = adapter->Next) {
    if (adapter->OperStatus != IfOperStatusUp ||
        adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
      continue;
    for (auto *unicast = adapter->FirstUnicastAddress; unicast;
         unicast = unicast->Next) {
      const auto *in =
          reinterpret_cast<sockaddr_in *>(unicast->Address.lpSockaddr);
      const ULONG prefix = unicast->OnLinkPrefixLength;
      if (prefix == 0 || prefix >= 32)
        continue;
      in_addr broadcast = in->sin_addr;
      broadcast.s_addr |= htonl(0xffffffffu >> prefix);
      char text[INET_ADDRSTRLEN] = {};
      if (inet_ntop(AF_INET, &broadcast, text, sizeof text))
        broadcasts.emplace_back(text);
    }
  }
  return broadcasts;
}

#else

std::vector<std::string>
local_ipv4_broadcasts() // [DevicePairing.md#local_ipv4_broadcasts]
{
  std::vector<std::string> broadcasts{"255.255.255.255"};
  ifaddrs *list = nullptr;
  if (getifaddrs(&list) != 0)
    return broadcasts;
  for (const ifaddrs *entry = list; entry; entry = entry->ifa_next) {
    if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET ||
        (entry->ifa_flags & IFF_LOOPBACK) ||
        !(entry->ifa_flags & IFF_RUNNING) ||
        !(entry->ifa_flags & IFF_BROADCAST) || !entry->ifa_broadaddr)
      continue;
    char text[INET_ADDRSTRLEN] = {};
    const auto *in =
        reinterpret_cast<const sockaddr_in *>(entry->ifa_broadaddr);
    if (inet_ntop(AF_INET, &in->sin_addr, text, sizeof text))
      broadcasts.emplace_back(text);
  }
  freeifaddrs(list);
  return broadcasts;
}

std::vector<std::string>
local_ipv4_addresses() // [DevicePairing.md#local_ipv4_addresses]
{
  std::vector<std::string> addresses;
  ifaddrs *list = nullptr;
  if (getifaddrs(&list) != 0)
    return addresses;
  for (const ifaddrs *entry = list; entry; entry = entry->ifa_next) {
    if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET ||
        (entry->ifa_flags & IFF_LOOPBACK) || !(entry->ifa_flags & IFF_RUNNING))
      continue; // IFF_RUNNING, not IFF_UP: a docker bridge without a container is up but leads nowhere
    char text[INET_ADDRSTRLEN] = {};
    const auto *in = reinterpret_cast<const sockaddr_in *>(entry->ifa_addr);
    if (inet_ntop(AF_INET, &in->sin_addr, text, sizeof text))
      addresses.emplace_back(text);
  }
  freeifaddrs(list);
  return addresses;
}

#endif

} // namespace AFS_Core

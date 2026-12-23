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
#include <UtilitiesConfig.h>
#include <chrono>
#include <filesystem>
#include <functional>
#include <utility>
#include <cstdint>
#include <ctime>
#include <mutex>
#include <string>
#include <vector>
export module afs_core.device_pairing;

export namespace AFS_Core {

class DevicePairing { // [DevicePairing.md#DevicePairing]
  std::filesystem::path dir_;
  mutable std::mutex mutex_;
  int failures_ = 0;
  std::filesystem::path token_file() const { return dir_ / "pairing.token"; }
  std::pair<std::string, std::time_t> read() const;

public:
  static constexpr std::chrono::minutes TOKEN_LIFETIME{10};
  static constexpr int FAILURE_LIMIT = 5; // [DevicePairing.md#FAILURE_LIMIT]
  DevicePairing() = default;
  explicit DevicePairing(std::filesystem::path dir) : dir_(std::move(dir)) {}
  void set_dir(const std::filesystem::path &dir);
  std::string begin(); // [DevicePairing.md#begin]
  void end();
  bool open() const;
  [[nodiscard]] bool
  redeem(const std::string &token); // [DevicePairing.md#redeem]
  [[nodiscard]] bool
  redeem_if(const std::function<bool(const std::string &token)>
                &matches); // [DevicePairing.md#redeem_if]
  std::string token() const;
  std::time_t expires() const;
};

struct PairingOffer { // [DevicePairing.md#PairingOffer]
  std::string pc_name;
  std::vector<std::string> addresses;
  uint16_t port = 0;
  std::string fingerprint;
  std::string token;
  std::time_t expires = 0;
};

inline constexpr std::string_view PAIRING_URL =
    "https://welsch-software.com/pair"; // [DevicePairing.md#qr_content]
std::string qr_content(const PairingOffer &offer);
std::string random_hex(size_t bytes);
std::string pc_name();
std::vector<std::string>
local_ipv4_addresses(); // [DevicePairing.md#local_ipv4_addresses]
std::vector<std::string>
local_ipv4_broadcasts(); // [DevicePairing.md#local_ipv4_broadcasts]

enum class PairingRole { Client, Server }; // [DevicePairing.md#pairing_proof]
std::string
pairing_code(const std::string &token); // [DevicePairing.md#pairing_code]
std::string
normalized_code(const std::string &typed); // [DevicePairing.md#normalized_code]
std::string grouped_code(const std::string &code);
std::string pairing_proof(
    const std::string &code, PairingRole role,
    const std::string &client_fingerprint,
    const std::string &server_fingerprint); // [DevicePairing.md#pairing_proof]

} // namespace AFS_Core

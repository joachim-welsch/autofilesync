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
#include <UtilitiesConfig.h>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include <ctime>
export module afs_core.peer_client;
export import afs_core.ssh_account;
export import afs_core.sync_base;
export import afs_core.web_dav;
export import afs_core.device;

export namespace AFS_Core {

namespace peer { // [PeerClient.md#peer]

using Entry = webdav::Entry;

std::optional<Entry> stat(const SshAccount &account, const std::string &path);
std::vector<Entry> list(const SshAccount &account, const std::string &path);
void make_directory(const SshAccount &account, const std::string &path);
void remove(const SshAccount &account, const std::string &path);
void move(const SshAccount &account, const std::string &from,
          const std::string &to);
[[nodiscard]] CopyResult download(const SshAccount &account,
                                  const std::string &path,
                                  const std::filesystem::path &local_file);
[[nodiscard]] CopyResult upload(const std::filesystem::path &local_file,
                                const SshAccount &account,
                                const std::string &path);
std::string home(const SshAccount &account); // [PeerClient.md#home]

struct Search { // [PeerClient.md#Search]
  uint16_t port = 0;
  std::vector<std::string> targets;
};
void use_identity_dir(
    const std::filesystem::path &dir); // [PeerClient.md#identity]
void use_search(const Search &search); // [PeerClient.md#Search]
void note_address(const std::string &device_id, const std::string &address,
                  uint16_t port);          // [PeerClient.md#addresses]
void forget(const std::string &device_id); // [PeerClient.md#pool]

struct PairingComputer { // [PeerClient.md#find_pairing_computers]
  std::string address;
  uint16_t port = 0;
  std::string name;
};
std::vector<PairingComputer> find_pairing_computers();

enum class PairResult {
  Paired,
  NotFound,
  WrongCode,
  Closed,
  SameComputer,
  Failed
}; // [PeerClient.md#pair_with]
struct PairOutcome {
  PairResult result = PairResult::Failed;
  std::optional<Device> device;
};
PairOutcome pair_with(const std::string &typed_code,
                      const std::string &address = {},
                      uint16_t port = 0); // [PeerClient.md#pair_with]

} // namespace peer

} // namespace AFS_Core

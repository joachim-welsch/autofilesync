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
#include <fstream>
#include <optional>
#include <string>
#include <vector>
export module afs_core.cloud_store;
export import afs_core.ssh_account;
export import afs_core.sync_base;
export import afs_core.web_dav;

export namespace AFS_Core {

namespace cloud_store { // [CloudStore.md#cloud_store]

using Entry = webdav::Entry;

[[nodiscard]] bool handles(const SshAccount &account);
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
[[nodiscard]] bool
reads_ranges(const SshAccount &account); // [CloudStore.md#ranges]
[[nodiscard]] bool download_range(const SshAccount &account,
                                  const std::string &path, std::fstream &out,
                                  std::uint64_t offset, std::uint64_t size,
                                  const http::Progress &progress);
[[nodiscard]] bool
uploads_parts(const SshAccount &account); // [CloudStore.md#parts]
[[nodiscard]] bool
replaces_whole(const SshAccount &account); // [CloudStore.md#replaces_whole]

} // namespace cloud_store

} // namespace AFS_Core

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
export module afs_core.s3;
export import afs_core.ssh_account;
export import afs_core.sync_base;
export import afs_core.web_dav;

export namespace AFS_Core {

namespace s3 { // [S3.md#s3]

using Entry = webdav::Entry;

std::optional<Entry> stat(const SshAccount &account, const std::string &path);
std::vector<Entry> list(const SshAccount &account,
                        const std::string &path); // [S3.md#list]
void make_directory(const SshAccount &account, const std::string &path);
void remove(const SshAccount &account,
            const std::string &path); // [S3.md#remove]
void move(const SshAccount &account, const std::string &from,
          const std::string &to); // [S3.md#move]
CopyResult
download(const SshAccount &account, const std::string &path,
         const std::filesystem::path &local_file); // [S3.md#download]
[[nodiscard]] CopyResult upload(const std::filesystem::path &local_file,
                                const SshAccount &account,
                                const std::string &path); // [S3.md#upload]
[[nodiscard]] bool
download_range(const SshAccount &account, const std::string &path,
               std::fstream &out, std::uint64_t offset, std::uint64_t size,
               const http::Progress &progress);   // [HttpClient.md#ranges]
inline constexpr std::uint64_t MAX_PARTS = 10000; // [S3.md#parts]
std::string start_parts(const std::filesystem::path &local_file,
                        const SshAccount &account,
                        const std::string &path); // [S3.md#parts]
std::optional<std::string> send_part(const SshAccount &account,
                                     const std::string &path,
                                     const std::string &upload_id, int number,
                                     std::ifstream &in, std::uint64_t offset,
                                     std::uint64_t size,
                                     const http::Progress &progress);
void finish_parts(const SshAccount &account, const std::string &path,
                  const std::string &upload_id,
                  const std::vector<std::string> &etags);
void abandon_parts(const SshAccount &account, const std::string &path,
                   const std::string &upload_id);

} // namespace s3

} // namespace AFS_Core

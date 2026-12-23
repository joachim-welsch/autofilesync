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

#include <string>
#include <optional>
#include <vector>
#include <atomic>
#include <UtilitiesConfig.h>
#include <cstdint>
#include <mutex>
#include <chrono>
#include <map>
#include <memory>
#include <utility>
#include <fstream>
#include <system_error>
#include <filesystem>
#include <string_view>
export module afs_core.sync_file_ssh;
export import afs_core.ssh_account;
export import afs_core.sync_base;
export import utilities.filesystem_util;

export namespace AFS_Core {

struct SshDirEntry {
  std::wstring name;
  bool is_directory = false;
  bool is_regular_file = false;
  bool is_symlink = false;
  uint64_t size = 0;
};

struct SshLink { // [SyncFileSsh.md#links]
  bool present = false;
  bool is_link = false;
  bool is_directory = false;
  bool to_directory = false;
  std::wstring text;
  bool resolves = false;
};

std::optional<SshAccount> get_account_from_path(const std::wstring &path);
std::string get_remote_path(const std::wstring &path);
std::string win_to_sftp_path(const std::string &win);

[[nodiscard]] CopyResult copy_ssh_to_fs(const std::wstring &src,
                                        const std::wstring &dest);
[[nodiscard]] CopyResult copy_ssh_to_ssh(const std::wstring &src,
                                         const std::wstring &dest);
[[nodiscard]] CopyResult copy_fs_to_ssh(const std::wstring &src,
                                        const std::wstring &dest);

[[nodiscard]] bool ssh_exists(const std::wstring &path);
[[nodiscard]] bool ssh_is_directory(const std::wstring &path);
[[nodiscard]] bool ssh_mkdir(const std::wstring &path);
[[nodiscard]] bool
ssh_mkdir_p(const std::wstring &path); // [SyncFileSsh.md#ssh_mkdir_p]
[[nodiscard]] bool ssh_remove_file(const std::wstring &path);
fsu::FileInfoResult ssh_remove_refusal(
    const std::wstring &path); // [SyncFileSsh.md#removal-refusal]
fsu::FileInfoResult
ssh_rmdir_refusal(const std::wstring &path); // [SyncFileSsh.md#removal-refusal]
[[nodiscard]] bool
ssh_rmdir(const std::wstring &path); // [SyncFileSsh.md#ssh_rmdir]
[[nodiscard]] bool ssh_read_only_filesystem(
    const std::wstring &path); // [SyncFileSsh.md#ssh_read_only_filesystem]
fsu::FileInfoResult
ssh_take_failure_reason();                 // [SyncFileSsh.md#failure-reason]
[[nodiscard]] bool ssh_copy_kept_target(); // [SyncFileSsh.md#target-kept]
std::optional<uint64_t>
ssh_room_for(const std::wstring &file,
             bool old_file_stays); // [SyncFileSsh.md#ssh_room_for]
#ifdef _TEST
void set_ssh_room_for_test(
    std::optional<uint64_t> bytes); // [SyncFileSsh.md#ssh_room_for]
#endif
[[nodiscard]] bool
ssh_rename(const std::wstring &from,
           const std::wstring &to); // [SyncFileSsh.md#ssh_rename]
std::vector<SshDirEntry> ssh_list_dir(const std::wstring &path);
[[nodiscard]] bool
ssh_keeps_links(const std::wstring &path); // [SyncFileSsh.md#links]
std::optional<SshLink>
ssh_link_info(const std::wstring &path); // [SyncFileSsh.md#links]
std::optional<std::wstring>
ssh_real_path(const std::wstring &path); // [SyncFileSsh.md#real-path]
fsu::FileInfoResult
ssh_create_link(const std::wstring &text,
                const std::wstring &at); // [SyncFileSsh.md#links]

#ifdef _TEST
extern std::atomic<int> ssh_segmented_files; // [SyncFileSsh.md#segments]
extern std::atomic<int> ssh_helper_segments;
extern std::atomic<int>
    ssh_is_directory_call_count; // [SyncFileSsh.md#ssh_is_directory_call_count]
#endif

} // namespace AFS_Core

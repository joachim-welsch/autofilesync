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
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
export module afs_core.item_status;
export import afs_core.sync_item;

export namespace AFS_Core {

struct ItemStatus {                      // [ItemStatus.md#ItemStatus]
  using Time = std::chrono::sys_seconds; // [ItemStatus.md#wall-clock]
  std::wstring source;                   // [ItemStatus.md#sides-must-match]
  std::wstring target;
  Time last_pass{};
  std::optional<Time> last_success;
  bool reachable = true;
  std::size_t errors = 0;
  std::wstring first_error;
  bool succeeded() const { return reachable && errors == 0; }
  bool operator==(const ItemStatus &) const = default;
};

enum class StatusKind { Inactive, NeverRun, Succeeded, Unreachable, Errors };

namespace item_status { // [ItemStatus.md#item_status]
using Time = ItemStatus::Time;
inline constexpr std::chrono::seconds WRITE_INTERVAL{
    60}; // [ItemStatus.md#WRITE_INTERVAL]
inline constexpr std::size_t MAX_ERROR_CHARS =
    300; // [ItemStatus.md#MAX_ERROR_CHARS]
Time current_time();
std::filesystem::path directory(); // [ItemStatus.md#directory]
std::filesystem::path
file_path(const std::filesystem::path &directory,
          const std::wstring &item_name); // [ItemStatus.md#file_path]
std::optional<ItemStatus>
read(const std::filesystem::path &file); // [ItemStatus.md#read]
[[nodiscard]] bool write(const std::filesystem::path &file,
                         const ItemStatus &status); // [ItemStatus.md#write]
void record(const SyncItem &item, const LastRun &run,
            Time now = current_time()); // [ItemStatus.md#record]
std::optional<ItemStatus>
of(const SyncItem &item); // [ItemStatus.md#sides-must-match]
void remove(const std::wstring &item_name);
StatusKind
kind(const SyncItem &item,
     const std::optional<ItemStatus> &status); // [ItemStatus.md#kind]
[[nodiscard]] bool problem(StatusKind kind);
std::wstring text(const SyncItem &item, const std::optional<ItemStatus> &status,
                  Time now = current_time()); // [ItemStatus.md#text]
} // namespace item_status

} // namespace AFS_Core

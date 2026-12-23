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
#include <mutex>
#include <map>
#include <chrono>
#include <UtilitiesConfig.h>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>
#include <fstream>
#include <system_error>
#include <filesystem>
#include <string_view>
#include <optional>
export module afs_core.check_path;
export import utilities.filesystem_util;

export namespace AFS_Core {

class CheckPath {
  mutable std::mutex drive_check_cache_mutex_;
  struct DriveCheckCacheEntry {
    bool result;
    fsu::FileInfoResult refusal;
    uint16_t time_interval;
    std::chrono::steady_clock::time_point timestamp;
  };
  mutable std::map<std::wstring, DriveCheckCacheEntry> drive_check_cache_;
  std::optional<DriveCheckCacheEntry> cached(
      const std::wstring &key) const; // [CheckPath.md#check-outside-the-lock]
  static bool expired(const DriveCheckCacheEntry &entry);
  bool both_sides_reachable(const std::wstring &source,
                            const std::wstring &dest) const;
  bool side_reachable(const std::wstring &pathname,
                      bool must_exist) const; // [CheckPath.md#side_reachable]
public:
  CheckPath() = default;
  bool operator()(const std::wstring &source, const std::wstring &dest,
                  bool ssh);
  fsu::FileInfoResult
  refusal(const std::wstring &source,
          const std::wstring &dest) const; // [CheckPath.md#refusal]
  bool ssh_path_reachable(const std::wstring &pathname, bool must_exist)
      const; // [CheckPath.md#ssh_path_reachable]
  bool path_exists(const std::wstring &pathname,
                   bool must_exist) const; // [CheckPath.md#path_exists]
};

uint16_t
next_check_interval(uint16_t previous_interval, bool repeats_previous_result,
                    bool reachable); // [CheckPath.md#next_check_interval]

[[nodiscard]] bool path_contains_volume_name(const std::wstring &path);
std::wstring volume_name(const std::wstring &path);
std::wstring root_name(const std::wstring &path);
std::wstring without_volume_spec(const std::wstring &path);

} // namespace AFS_Core

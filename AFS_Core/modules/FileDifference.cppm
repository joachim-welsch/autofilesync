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
#include <string>
#include <filesystem>
#include <optional>
#include <cstdint>
#include <chrono>
#include <set>
#include <vector>
#include <memory>
#include <map>
export module afs_core.file_difference;
export import afs_core.sync_item;
export import afs_core.sync_state;
export import utilities.filesystem_util;

export namespace AFS_Core {

struct ObservedFile {
  uint64_t size = 0;
  std::filesystem::file_time_type time{};
};
std::optional<ObservedFile>
observe_file(const std::wstring &path,
             bool ssh); // [FileDifference.md#observe_file]
struct SideObserved {   // [FileDifference.md#observe_side]
  std::optional<ObservedFile> file;
  std::wstring error;
  Utilities::FilesystemUtil::FileInfoResult reason =
      Utilities::FilesystemUtil::FileInfoResult::OK;
};
SideObserved observe_side(const std::wstring &path, bool ssh);

class FileDifference {
public:
  enum class Result {
    Equal,
    SourceModified,
    DestModified,
    DestNotExists,
    SourceNotExits,
    SourceDriveNotMounted,
    DestDriveNotMounted,
    ContentConflict,
    SourceDeleted,
    DestDeleted,
    BothModified,
    NeitherExists,
    SourceNotReadable,
    DestNotReadable,
    Undefined
  }; // [FileDifference.md#three-way]
  enum class Side {
    Readable,
    Absent,
    Unmounted,
    NotReadable
  }; // [FileDifference.md#absent]
private:
  const std::wstring source_;
  const std::wstring dest_;
  uint64_t sourcesize_ = 0, destsize_ = 0;
  std::filesystem::file_time_type sourcetime_{}, desttime_{};
  CompareItems ci_;
  SSHPATH ssh_{SSHPATH::none};
  bool two_way_sync_ = false;
  bool dest_encrypted_ = false;     // [FileDifference.md#encrypted-target]
  const FileState *base_ = nullptr; // [FileDifference.md#three-way]
  Result result_ = Result::Equal;
  std::wstring read_error_; // [FileDifference.md#not-readable]
  Utilities::FilesystemUtil::FileInfoResult read_refusal_ =
      Utilities::FilesystemUtil::FileInfoResult::OK;
  Result result_of(Side source, Side dest) const;
  bool newer(std::filesystem::file_time_type a,
             std::filesystem::file_time_type b) const;
  bool unchanged(uint64_t size, std::filesystem::file_time_type time,
                 std::filesystem::file_time_type base_time)
      const; // [FileDifference.md#unchanged]
  bool alike() const;
  bool left_encrypted() const; // [FileDifference.md#left-encrypted]
  Result source_missing(bool dest_absent) const;
  Result dest_missing() const;
  Result compare_with_base() const;
  Result compare_metadata(std::filesystem::file_time_type sourcetime,
                          std::filesystem::file_time_type desttime) const;
  void compare_content(std::filesystem::file_time_type sourcetime,
                       std::filesystem::file_time_type desttime);

public:
  FileDifference(const std::wstring &source, const std::wstring &dest,
                 const CompareItems &ci, SSHPATH ssh = SSHPATH::none,
                 bool two_way_sync = false, const FileState *base = nullptr,
                 bool dest_encrypted = false);
  uint64_t operator()();
  Result result() const { return result_; }
  const std::wstring &read_error() const
  {
    return read_error_;
  } // [FileDifference.md#not-readable]
  Utilities::FilesystemUtil::FileInfoResult read_refusal() const
  {
    return read_refusal_;
  }
  bool has_base() const { return base_ != nullptr; }
  bool same_time(std::filesystem::file_time_type a,
                 std::filesystem::file_time_type b) const
  {
    return !newer(a, b) && !newer(b, a);
  } // within the item's tolerance
  bool dest_newer() const
  {
    return newer(desttime_, sourcetime_);
  } // beyond the tolerance; a tie is not newer
  uint64_t source_size() const { return sourcesize_; }
  uint64_t dest_size() const { return destsize_; }
  std::filesystem::file_time_type source_time() const { return sourcetime_; }
  std::filesystem::file_time_type dest_time() const { return desttime_; }
};

} // namespace AFS_Core

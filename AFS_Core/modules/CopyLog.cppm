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
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
#ifdef _WXWIDGETS
#include <wx/app.h>
#endif
export module afs_core.copy_log;
export import afs_core.sync_item;
export import afs_core.global;
export import utilities.filesystem_util;

export namespace AFS_Core {

class SyncReport {
  uint64_t bytes_transfered_ = 0;
  WStringVector errors_;
  struct Shortage { // [CopyLog.md#shortage]
    std::size_t files = 0;
    uint64_t bytes = 0;
    std::wstring first_file;
    std::wstring reason;
    std::optional<std::size_t> entry;
  } shortage_;
  bool abandoned_ = false; // [CopyLog.md#abandon]
public:
  struct Hint { // [CopyLog.md#hints]
    std::size_t count = 0;
    std::wstring first;
  };

private:
  std::map<std::string, Hint> hints_;

public:
  static constexpr std::size_t MAX_ERRORS = 100;
  void transferred(uint64_t bytes) { bytes_transfered_ += bytes; }
  void error(const std::wstring &message);
  void abandon(const std::wstring &message); // [CopyLog.md#abandon]
  bool abandoned() const { return abandoned_; }
  void hint(const char *message_id,
            const std::wstring &example); // [CopyLog.md#hints]
  const std::map<std::string, Hint> &hints() const { return hints_; }
  std::vector<std::wstring> hint_lines() const; // [CopyLog.md#hints]
  void shortage(const std::wstring &file, uint64_t needed, uint64_t available,
                fsu::FileInfoResult reason =
                    fsu::FileInfoResult::DiskFull); // [CopyLog.md#shortage]
  uint64_t bytes_transferd() const { return bytes_transfered_; }
  const WStringVector &errors() const { return errors_; }
  bool successful() const { return errors_.empty() && shortage_.files == 0; }
  bool empty() const { return bytes_transfered_ == 0 && successful(); }
};

class SyncReportGuard { // [CopyLog.md#SyncReportGuard]
  SyncReport *previous_;

public:
  explicit SyncReportGuard(SyncReport *report);
  ~SyncReportGuard();
  SyncReportGuard(const SyncReportGuard &) = delete;
  SyncReportGuard &operator=(const SyncReportGuard &) = delete;
};

enum class Reach { File, Item, Shortage, Hint }; // [CopyLog.md#reach]
Reach reach_of(fsu::FileInfoResult reason);      // [CopyLog.md#reach]
void report_sync_error(
    const std::wstring &message); // [CopyLog.md#report_sync_error]
void report_sync_refusal(const std::wstring &message,
                         fsu::FileInfoResult refusal); // [CopyLog.md#abandon]
[[nodiscard]] bool sync_abandoned();                   // [CopyLog.md#abandon]
void report_sync_hint(const char *message_id,
                      const std::wstring &example); // [CopyLog.md#hints]
void report_sync_shortage(
    const std::wstring &file, uint64_t needed, uint64_t available,
    fsu::FileInfoResult reason =
        fsu::FileInfoResult::DiskFull); // [CopyLog.md#shortage]
void report_sync_volume(uint64_t bytes);

[[nodiscard]] bool
write_copy_log(const std::filesystem::path &directory, const SyncItem &item,
               std::size_t files,
               const SyncReport &report); // [CopyLog.md#write_copy_log]

std::filesystem::path copy_log_file_path(
    const std::filesystem::path &directory,
    const std::wstring &
        item_name); // the proof file write_copy_log() appends an item's entries to

} // namespace AFS_Core

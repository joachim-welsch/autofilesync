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
#include <tuple>
#include <functional>
#include <optional>
#include <set>
#ifdef _TEST
#include <atomic>
#endif
#include <UtilitiesConfig.h>
#include <cstdint>
#include <string>
#include <mutex>
#include <chrono>
#include <map>
#include <memory>
#include <utility>
#include <vector>
#include <fstream>
#include <system_error>
#include <filesystem>
#include <string_view>
export module afs_core.sync_file;
export import afs_core.sync_base;
export import afs_core.file_difference;
export import afs_core.sync_plan;
export import utilities.filesystem_util;

export namespace AFS_Core {

struct CopyFailure { // [SyncFile.md#copy-failure-reason]
  fsu::FileInfoResult reason = fsu::FileInfoResult::OK;
  std::wstring text;
};

#ifdef _TEST
void set_copy_hooks_for_test(
    std::function<void()> before,
    std::function<void()> after); // [SyncFile.md#copy-hooks]
#endif

struct CopyFault { // [SyncFile.md#copy-unverified]
  fsu::FileInfoResult reason = fsu::FileInfoResult::OK;
  std::wstring message;
};

class SyncFile : public SyncBase {
  bool transfer_filename_ = false;
  std::wstring state_key_; // [SyncFile.md#state]

  [[nodiscard]] bool copy_source_to_dest(const std::wstring &source,
                                         const std::wstring &destination,
                                         uint64_t size);
  [[nodiscard]] bool copy_dest_to_source(const std::wstring &destination,
                                         const std::wstring &source,
                                         uint64_t size);
  [[nodiscard]] bool save_copy_file(const std::wstring &src,
                                    const std::wstring &dest);
  struct Compared { // [SyncFile.md#compared]
    std::wstring source;
    std::wstring target;
    std::optional<ObservedFile> source_seen;
    std::optional<ObservedFile> target_seen;
  };
  std::optional<Compared> compared_; // [SyncFile.md#compared]
  const std::optional<ObservedFile> *
  seen(const std::wstring &file) const; // [SyncFile.md#compared]
  bool target_changed(
      const std::wstring &dest) const; // [SyncFile.md#target-changed]
  bool too_large(const FileDifference &fd,
                 const std::wstring &source) const; // [SyncFile.md#size-filter]
  bool deletion_unconfirmed(PlannedAction action, const FileDifference &fd,
                            const std::wstring &source,
                            const std::wstring &destination)
      const; // [SyncFile.md#deletion-confirmed]
  fsu::FileInfoResult encrypted_copy_fault(
      const std::wstring &src,
      const std::wstring &dest) const; // [SyncFile.md#encrypted-copy-verified]
  fsu::FileInfoResult local_copy_fault(const std::wstring &src,
                                       const std::wstring &dest,
                                       bool encrypted) const;
  CopyFault copy_fault(const std::wstring &src, const std::wstring &dest,
                       const std::optional<ObservedFile> &read)
      const; // [SyncFile.md#copy-verified]
  [[nodiscard]] CopyResult core_copy_function(const std::wstring &src,
                                              const std::wstring &dest);
  CopyFailure copy_failure_; // [SyncFile.md#copy-failure-reason]
  void pre_copy(const std::wstring &dest);
  void carry_rights(const std::wstring &src, const std::wstring &dest)
      const; // [SyncFile.md#attribute-failure]
  std::optional<PlannedAction>
  decide(const FileDifference &fd) const;      // [SyncFile.md#decide]
  bool not_readable(const FileDifference &fd); // [SyncFile.md#not-readable]
  bool side_away(const FileDifference &fd);    // [SyncFile.md#side-away]
  bool refused(const std::wstring &file,
               fsu::FileInfoResult refusal) const; // [SyncFile.md#refused]
  std::set<std::wstring> unstamped_;               // [SyncFile.md#restamp]
  bool
  time_refused(const std::wstring &file,
               fsu::FileInfoResult refusal); // [SyncFile.md#file-time-failure]
  bool only_time_differs(
      const FileDifference &fd, const std::wstring &source,
      const std::wstring &destination) const; // [SyncFile.md#restamp]
  [[nodiscard]] bool
  restamped(const FileDifference &fd, const std::wstring &source,
            const std::wstring &destination);        // [SyncFile.md#restamp]
  bool read_refused(const std::wstring &file) const; // [SyncFile.md#refused]
  bool space_short(const std::wstring &file,
                   uint64_t needed) const; // [SyncFile.md#disk-full]
  void report_failed_copy(const std::wstring &src, const std::wstring &dest)
      const; // [SyncFile.md#copy-failure-reason]
  bool copy_refused(const std::wstring &src, const std::wstring &dest,
                    uint64_t size) const; // [SyncFile.md#refused]
  bool empty_file_skipped(const FileDifference &fd, PlannedAction action)
      const; // [SyncFile.md#empty-source-file]
  void sync_difference(const FileDifference &fd, const std::wstring &source,
                       const std::wstring &destination, uint64_t filesize);
  void carry_out(PlannedAction action, const FileDifference &fd,
                 const std::wstring &source, const std::wstring &destination,
                 uint64_t filesize);
  [[nodiscard]] bool perform(PlannedAction action, const FileDifference &fd,
                             const std::wstring &source,
                             const std::wstring &destination,
                             uint64_t filesize);
  void update_state(PlannedAction action, const std::wstring &source,
                    const std::wstring &destination); // [SyncFile.md#state]
  void settle_state(const FileDifference &fd);
  const FileState *file_base() const; // [SyncFile.md#file-base]
  [[nodiscard]] bool ensure_parent_dir(
      PlannedAction action, const std::wstring &source,
      const std::wstring &destination); // [SyncFile.md#parent-of-a-kept-file]
  [[nodiscard]] bool create_parent_dir(const std::wstring &path, bool ssh,
                                       bool in_source);
  [[nodiscard]] bool
  rename_instead(PlannedAction action, const FileDifference &fd,
                 const std::wstring &source,
                 const std::wstring &destination); // [SyncFile.md#renames]
  std::optional<std::wstring> rename_candidate(const FileDifference &fd,
                                               bool new_in_source) const;
  bool old_file_moved_away(const FileDifference &fd,
                           const std::wstring &old_key, bool new_in_source,
                           bool pending) const;
  [[nodiscard]] bool rename_path(const std::wstring &from,
                                 const std::wstring &to, bool ssh,
                                 bool in_source);
  [[nodiscard]] bool defer_deletion(
      PlannedAction action, const FileDifference &fd,
      const std::wstring &source,
      const std::wstring &destination); // [SyncFile.md#deferred-deletions]
  [[nodiscard]] bool resolve_conflict(
      PlannedAction action, const FileDifference &fd,
      const std::wstring &source,
      const std::wstring &destination); // [SyncFile.md#conflict-copies]
  void record_pair(const std::wstring &key, const std::wstring &source,
                   const std::wstring &destination);
  [[nodiscard]] bool delete_target_file(const std::wstring &source,
                                        const std::wstring &destination);
  [[nodiscard]] bool delete_source_file(const std::wstring &source,
                                        const std::wstring &destination);
  void set_ssh();
  bool ssh_source() const;
  bool ssh_dest() const;

public:
  SyncFile(const SyncItem &si, std::size_t &copy_count, bool only_count = false,
           bool transfer_filename = false, SyncState *state = nullptr,
           const std::wstring &state_root = L"",
           const std::wstring &target_root = L"");
  void operator()();
  void carry_out_deferred(
      const PendingDeletion &deletion); // [SyncFile.md#deferred-deletions]
#ifdef _TEST
  [[nodiscard]] bool test_save_copy_file(const std::wstring &src,
                                         const std::wstring &dest)
  {
    return save_copy_file(src, dest);
  }
  void test_copy_dest_to_source(const std::wstring &destination,
                                const std::wstring &source, uint64_t size = 0)
  {
    std::ignore = copy_dest_to_source(destination, source, size);
  }
#endif
};

std::wstring conflict_copy_name(const std::wstring &path,
                                bool ssh); // [SyncFile.md#conflict-copy-name]

#ifdef _TEST
extern std::atomic<int> wait_for_updated_filetime_call_count;
#endif

inline bool SyncFile::ssh_dest() const
{
  return ssh_ == SSHPATH::dest || ssh_ == SSHPATH::both;
}

inline bool SyncFile::ssh_source() const
{
  return ssh_ == SSHPATH::source || ssh_ == SSHPATH::both;
}

} // namespace AFS_Core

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
#include "AfsCommon.h"
#include <chrono>
#include <sstream>
#include <filesystem>
#include <string>
#include <optional>
module afs_core.file_difference;
import afs_core.synchronize;
import afs_core.ssh_file_inspector;
import afs_core.config;
import afs_core.age;
import afs_core.target_encryption;
import utilities.str_util;
import utilities.file_time;
import utilities.filesystem_util;
import utilities.logging;
import utilities.translation;

namespace AFS_Core {

namespace fs = std::filesystem;

using std::wstring;
using namespace util;

static wstring to_wstring(FileDifference::Result r)
{
  using Result = FileDifference::Result;
  switch (r) {
  case Result::Equal:
    return L"Equal";
  case Result::SourceModified:
    return L"SourceModified";
  case Result::DestModified:
    return L"DestModified";
  case Result::DestNotExists:
    return L"DestNotExists";
  case Result::SourceNotExits:
    return L"SourceNotExits";
  case Result::SourceDriveNotMounted:
    return L"SourceDriveNotMounted";
  case Result::DestDriveNotMounted:
    return L"DestDriveNotMounted";
  case Result::ContentConflict:
    return L"ContentConflict";
  case Result::SourceDeleted:
    return L"SourceDeleted";
  case Result::DestDeleted:
    return L"DestDeleted";
  case Result::BothModified:
    return L"BothModified";
  case Result::NeitherExists:
    return L"NeitherExists";
  case Result::SourceNotReadable:
    return L"SourceNotReadable";
  case Result::DestNotReadable:
    return L"DestNotReadable";
  case Result::Undefined:
    break;
  }
  return L"Undefined";
}

FileDifference::FileDifference(const wstring &source, const wstring &dest,
                               const CompareItems &ci, SSHPATH ssh,
                               bool two_way_sync, const FileState *base,
                               bool dest_encrypted)
    : source_(source), dest_(dest), ci_(ci), ssh_(ssh),
      two_way_sync_(two_way_sync), dest_encrypted_(dest_encrypted),
      base_(two_way_sync ? base
                         : nullptr) // [FileDifference.md#base-only-two-way]
{
  if (dest_encrypted_) { // [FileDifference.md#encrypted-target]
    ci_.content(false);
    ci_.time(true);
  }
  if (ssh_ != SSHPATH::none &&
      ci_.content()) { // [FileDifference.md#ssh-content-fallback]
    ci_.content(false);
    ci_.size(true);
    ci_.time(true);
    log_debug(L"content comparison is not available for SSH paths - comparing "
              L"size and time instead");
  }
}

using Side = FileDifference::Side;

namespace {
struct SideRead { // [FileDifference.md#SideRead]
  Side side = Side::Absent;
  ObservedFile file;
  wstring error;
  fsu::FileInfoResult reason = fsu::FileInfoResult::OK;
};

SideRead away(const wstring &message, fsu::FileInfoResult reason)
{
  return {Side::Unmounted,
          {},
          message,
          reason}; // [FileDifference.md#ssh-error-is-not-absence]
}

SideRead failed_read(const char *message_id, const wstring &fname,
                     const std::exception &e, LogLevel level)
{
  const RemoteFailure *told = dynamic_cast<const RemoteFailure *>(&e);
  const wstring message = translation::translate(message_id) + fname + L": " +
                          string_to_wstring(e.what());
  level == LogLevel::Warning ? log_warning(message) : log_error(message);
  return away(message, told != nullptr ? told->reason
                                       : fsu::FileInfoResult::UnknownError);
}

SideRead misconfigured(const char *message_id, const wstring &name)
{
  const wstring message = translation::translate(message_id) + name;
  log_error(message);
  return away(message, fsu::FileInfoResult::UnknownError);
}
} // namespace

static SideRead read_ssh_side(const std::wstring &fname)
{
  const auto colon_pos = fname.find(L':');
  if (colon_pos == std::wstring::npos || colon_pos == 0)
    return misconfigured("ssh_path_invalid", fname);
  const std::wstring ssh_name = fname.substr(0, colon_pos);
  const std::wstring remote_path = fname.substr(colon_pos + 1);
  const std::optional<SshAccount> account =
      Config::instance().find_ssh_account_by_name(
          util::wstring_to_string(ssh_name));
  if (!account)
    return misconfigured("ssh_account_not_found", ssh_name);
  try {
    SshFileInspector inspector(account.value());
    const RemoteFileInfo info =
        inspector.inspect_file(wstring_to_string(remote_path));
    if (!info.exists)
      return {}; // connected and confirmed absent
    return {Side::Readable,
            {info.size_bytes, file_time::to_file_time(info.raw_mtime)},
            {}}; // [FileDifference.md#remote-time-conversion]
  } catch (const SshUnreachable &e) {
    return failed_read(
        "ssh_not_reachable_for", fname, e,
        LogLevel::Warning); // [FileDifference.md#unreachable-is-a-warning]
  } catch (const std::exception &e) {
    return failed_read("ssh_read_error_for", fname, e, LogLevel::Error);
  }
}

static Side side_of(fsu::FileInfoResult result) // [FileDifference.md#absent]
{
  switch (result) {
  case fsu::FileInfoResult::OK:
    return Side::Readable;
  case fsu::FileInfoResult::FileNotExist:
  case fsu::FileInfoResult::DirectoryNotExist:
    return Side::Absent;
  case fsu::FileInfoResult::DriveNotMounted:
    return Side::Unmounted;
  default:
    return Side::NotReadable;
  }
}

static SideRead read_file_info(const std::wstring &fname, bool ssh)
{
  if (ssh)
    return read_ssh_side(fname);
  SideRead read;
  const fsu::FileInfoResult result =
      fsu::fileinfo(fname, read.file.size, read.file.time);
  read.side = side_of(result);
  if (read.side == Side::Readable)
    return read;
  const wstring message = fsu::make_error_message(result) + L": " + fname;
  log_info(message);
  if (read.side != Side::Absent) { // [FileDifference.md#not-readable]
    read.error = message;
    read.reason = result;
  }
  return read;
}

SideObserved observe_side(const wstring &path,
                          bool ssh) // [FileDifference.md#observe_side]
{
  SideRead read = read_file_info(path, ssh);
  return {read.side == Side::Readable ? std::optional(read.file) : std::nullopt,
          std::move(read.error), read.reason};
}

std::optional<ObservedFile>
observe_file(const wstring &path, bool ssh) // [FileDifference.md#observe_file]
{
  return observe_side(path, ssh).file;
}

FileDifference::Result
FileDifference::result_of(Side source,
                          Side dest) const // [FileDifference.md#not-readable]
{
  if (source == Side::Unmounted)
    return Result::SourceDriveNotMounted;
  if (dest == Side::Unmounted)
    return Result::DestDriveNotMounted;
  if (source == Side::NotReadable)
    return Result::SourceNotReadable;
  if (dest == Side::NotReadable)
    return Result::DestNotReadable;
  if (source == Side::Absent)
    return source_missing(dest == Side::Absent);
  if (dest == Side::Absent)
    return dest_missing();
  return base_ ? compare_with_base() : compare_metadata(sourcetime_, desttime_);
}

uint64_t FileDifference::operator()()
{
  const SideRead source =
      read_file_info(source_, ssh_ == SSHPATH::source || ssh_ == SSHPATH::both);
  const SideRead dest =
      read_file_info(dest_, ssh_ == SSHPATH::dest || ssh_ == SSHPATH::both);
  sourcesize_ = source.file.size;
  sourcetime_ = source.file.time;
  destsize_ = dest.file.size;
  desttime_ = dest.file.time;
  if (read_error_.empty()) {
    const SideRead &refused = source.error.empty() ? dest : source;
    read_error_ = refused.error;
    read_refusal_ = refused.reason;
  }
  result_ = result_of(source.side, dest.side);
  if (result_ == Result::Equal && ci_.content())
    compare_content(sourcetime_, desttime_);
  log_debug(wstring(L"FileDifference result: ") + to_wstring(result_));
  return sourcesize_;
}

FileDifference::Result FileDifference::source_missing(
    bool dest_absent) const // [FileDifference.md#three-way]
{
  if (dest_absent)
    return Result::NeitherExists;
  return base_ && unchanged(destsize_, desttime_, base_->target_time)
             ? Result::SourceDeleted
             : Result::SourceNotExits;
}

FileDifference::Result FileDifference::dest_missing() const
{
  return base_ && unchanged(sourcesize_, sourcetime_, base_->source_time)
             ? Result::DestDeleted
             : Result::DestNotExists;
}

bool FileDifference::unchanged(
    uint64_t size, fs::file_time_type time,
    fs::file_time_type base_time) const // [FileDifference.md#unchanged]
{
  return size == base_->size && !newer(time, base_time) &&
         !newer(base_time, time);
}

bool FileDifference::alike() const // [FileDifference.md#both-changed-alike]
{
  return sourcesize_ == destsize_ && !newer(sourcetime_, desttime_) &&
         !newer(desttime_, sourcetime_);
}

FileDifference::Result
FileDifference::compare_with_base() const // [FileDifference.md#three-way]
{
  const bool source_changed =
      !unchanged(sourcesize_, sourcetime_, base_->source_time);
  const bool dest_changed =
      !unchanged(destsize_, desttime_, base_->target_time);
  if (source_changed && dest_changed) // [FileDifference.md#both-changed-alike]
    return alike() ? Result::Equal : Result::BothModified;
  if (source_changed)
    return Result::SourceModified;
  return dest_changed ? Result::DestModified : Result::Equal;
}

bool FileDifference::newer(fs::file_time_type a, fs::file_time_type b)
    const // [FileDifference.md#time-tolerance]
{
  const std::chrono::seconds tolerance(ci_.time_tolerance_seconds());
  if (ssh_ == SSHPATH::none)
    return file_time::greater(
        a, b + std::chrono::duration_cast<fs::file_time_type::duration>(
                   tolerance));
  return file_time::to_time_t(a) >
         file_time::to_time_t(b) +
             tolerance.count(); // [FileDifference.md#second-resolution]
}

bool FileDifference::left_encrypted()
    const // [FileDifference.md#left-encrypted]
{
  if (dest_encrypted_ || two_way_sync_ ||
      destsize_ != age::encrypted_size(sourcesize_))
    return false;
  const bool remote = ssh_ == SSHPATH::dest || ssh_ == SSHPATH::both;
  return remote || target_encryption::encrypted_file(fs::path(dest_));
}

FileDifference::Result
FileDifference::compare_metadata(fs::file_time_type sourcetime,
                                 fs::file_time_type desttime) const
{
  if (left_encrypted())
    return Result::SourceModified;
  if (ci_.time() && newer(desttime, sourcetime))
    return Result::DestModified;
  if (ci_.time() && newer(sourcetime, desttime))
    return Result::SourceModified;
  if (dest_encrypted_) // [FileDifference.md#encrypted-target]
    return destsize_ == age::encrypted_size(sourcesize_)
               ? Result::Equal
               : Result::SourceModified;
  if (ci_.size() && sourcesize_ > destsize_)
    return Result::SourceModified;
  if (ci_.size() && destsize_ > sourcesize_)
    return Result::DestModified;
  return Result::Equal;
}

void FileDifference::compare_content(
    fs::file_time_type sourcetime,
    fs::file_time_type desttime) // [FileDifference.md#ssh-content-fallback]
{
  if (sourcesize_ > 1000000)
    Synchronize::report_file(L"", sourcesize_); // [SyncProgress.md#file]
  const fsu::ContentComparison comparison =
      fsu::compare_content(source_, dest_);
  if (comparison.equal)
    return;
  if (comparison.refusal !=
      fsu::FileInfoResult::OK) { // [FileDifference.md#not-readable]
    result_ = comparison.refused_file == source_ ? Result::SourceNotReadable
                                                 : Result::DestNotReadable;
    read_error_ = fsu::make_error_message(comparison.refusal) + L": " +
                  comparison.refused_file;
    log_info(read_error_);
    return;
  }
  if (two_way_sync_ && sourcesize_ == destsize_ &&
      !newer(sourcetime, desttime) && !newer(desttime, sourcetime))
    result_ = Result::ContentConflict; // [FileDifference.md#content-conflict]
  else
    result_ = two_way_sync_ && newer(desttime, sourcetime)
                  ? Result::DestModified
                  : Result::SourceModified;
}

} // namespace AFS_Core

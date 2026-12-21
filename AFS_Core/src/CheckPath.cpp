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
#include <sstream>
#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <mutex>
#include <map>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>
#include <fstream>
#include <system_error>
#include <string_view>
module afs_core.check_path;
import afs_core.config;
import afs_core.ssh_account;
import afs_core.ssh_file_inspector;
import utilities.logging;
import utilities.str_util;
import utilities.mounted_drives;
import utilities.translation;
import utilities.filesystem_util;

namespace AFS_Core {

using namespace util;
using std::wstring;
namespace fs = std::filesystem;

namespace {
thread_local fsu::FileInfoResult last_refusal =
    fsu::FileInfoResult::OK; // [CheckPath.md#check-outside-the-lock]
constexpr uint16_t BASE_INTERVAL = 2;
constexpr uint16_t MAX_INTERVAL_REACHABLE =
    3600; // re-checking rarely is cheap and does not change the outcome
constexpr uint16_t MAX_INTERVAL_UNREACHABLE =
    300; // [CheckPath.md#max-interval-unreachable]

std::optional<SshAccount>
ssh_account_of_path(const wstring &path,
                    wstring &remote_path) // [CheckPath.md#ssh_account_of_path]
{
  const auto colon_pos = path.find(L':');
  if (colon_pos == wstring::npos || colon_pos == 0)
    return std::nullopt;
  const wstring account_name = path.substr(0, colon_pos);
  auto account = Config::instance().find_ssh_account_by_name(
      wstring_to_string(account_name));
  if (!account.has_value())
    return std::nullopt;
  remote_path = path.substr(colon_pos + 1);
  return account;
}

#ifdef _UNIX
bool target_usable(const fs::path &target) // [CheckPath.md#path_exists]
{
  if (!MountedDrives::instance().drive_mounted(target))
    return false;
  const fs::path directory =
      target.has_filename() ? target : target.parent_path();
  std::error_code ec;
  return fs::exists(directory, ec) ||
         fs::is_directory(directory.parent_path(), ec);
}
#endif
} // namespace

bool path_contains_volume_name(const wstring &path)
{
  const auto open_parenthesis_pos = path.find(L'(');
  const auto colon_pos = path.find(L':');
  const bool retval = open_parenthesis_pos != wstring::npos &&
                      colon_pos != wstring::npos &&
                      open_parenthesis_pos < colon_pos;
  log_debug("path_contains_volume_name " + wstring_to_string(path) + ": ",
            retval);
  return retval;
}

wstring volume_name(const wstring &path)
{
  log_debug(L"volume_name() " + path);
  if (!path_contains_volume_name(path))
    return {};
  return path.substr(0, path.find(L'(') - 1);
}

uint16_t next_check_interval(uint16_t previous_interval,
                             bool repeats_previous_result, bool reachable)
{
  if (!repeats_previous_result)
    return BASE_INTERVAL;
  const uint16_t max_interval =
      reachable ? MAX_INTERVAL_REACHABLE : MAX_INTERVAL_UNREACHABLE;
  const uint32_t doubled = static_cast<uint32_t>(previous_interval) * 2u;
  return doubled > max_interval ? max_interval : static_cast<uint16_t>(doubled);
}

bool CheckPath::path_exists(const wstring &pathname, bool must_exist) const
{
  log_debug(L"CheckPath::path_exists()");
#ifdef _UNIX
  if (!must_exist)
    return target_usable(pathname);
  std::error_code ec;
  return fs::exists(pathname, ec);
#else
  const wstring drive_name = root_name(pathname);
  if (path_contains_volume_name(pathname) &&
      !fsu::volume_exists(drive_name, volume_name(pathname)))
    return false;
  if (!must_exist) // [CheckPath.md#target-need-not-exist]
    return fsu::drive_exists(drive_name);
  std::error_code ec;
  return fs::exists(without_volume_spec(pathname), ec);
#endif
}

bool CheckPath::ssh_path_reachable(const wstring &pathname,
                                   bool must_exist) const
{
  log_debug(L"ssh_path_reachable: " + pathname);
  wstring remote_path;
  auto account = ssh_account_of_path(pathname, remote_path);
  if (!account
           .has_value()) { // no account for this prefix: nothing can be resolved
    log_error(translation::translate("ssh_account_not_found_for") + pathname);
    return false;
  }
  try {
    SshFileInspector inspector(
        account.value()); // [CheckPath.md#ssh-inspector-connects]
    if (!must_exist)
      return true;
    const RemoteFileInfo info = inspector.inspect_file(wstring_to_string(
        remote_path)); // [CheckPath.md#remote-absence-is-definite]
    if (!info.exists)
      log_info(translation::translate("ssh_path_not_exist") + pathname);
    return info.exists;
  } catch (const RemoteFailure &e) { // [CheckPath.md#refusal]
    last_refusal = e.reason;
    log_info(translation::translate("ssh_path_not_reachable") + pathname +
             L" - " + string_to_wstring(e.what()));
    return false;
  } catch (const std::exception &e) {
    log_info(translation::translate("ssh_path_not_reachable") + pathname +
             L" - " + string_to_wstring(e.what()));
    return false;
  } catch (...) {
    log_info(translation::translate("ssh_path_not_reachable") + pathname);
    return false;
  }
}

bool CheckPath::side_reachable(const wstring &pathname, bool must_exist) const
{
  wstring remote_path;
  if (ssh_account_of_path(pathname, remote_path).has_value())
    return ssh_path_reachable(pathname, must_exist);
  return path_exists(pathname, must_exist);
}

bool CheckPath::expired(const DriveCheckCacheEntry &entry)
{
  const auto age = std::chrono::duration_cast<std::chrono::seconds>(
                       std::chrono::steady_clock::now() - entry.timestamp)
                       .count();
  return age >= entry.time_interval;
}

bool CheckPath::both_sides_reachable(const std::wstring &source,
                                     const std::wstring &dest) const
{
  bool result = true; // [CheckPath.md#reachability-rules]
  last_refusal = fsu::FileInfoResult::OK;
  if (!side_reachable(source, true)) {
    log_info(translation::translate("source_dir_not_reachable") + source);
    result = false;
  }
  if (!side_reachable(dest, false)) {
    log_info(translation::translate("target_dir_not_reachable") + dest);
    result = false;
  }
  return result;
}

std::optional<CheckPath::DriveCheckCacheEntry> CheckPath::cached(
    const std::wstring &key) const // [CheckPath.md#check-outside-the-lock]
{
  const std::lock_guard<std::mutex> lock(drive_check_cache_mutex_);
  const auto entry = drive_check_cache_.find(key);
  return entry == drive_check_cache_.end() ? std::nullopt
                                           : std::optional(entry->second);
}

bool CheckPath::operator()(
    const std::wstring &source, const std::wstring &dest,
    [[maybe_unused]] bool ssh) // [CheckPath.md#operator-ignores-ssh-flag]
{
  const std::wstring cache_key = source + L"|" + dest;
  const std::optional<DriveCheckCacheEntry> previous = cached(cache_key);
  if (previous && !expired(*previous)) {
    log_debug(L"CheckPath: cached result for " + cache_key);
    return previous->result;
  }
  const bool result = both_sides_reachable(
      source, dest); // [CheckPath.md#check-outside-the-lock]
  const uint16_t previous_interval =
      previous ? previous->time_interval
               : BASE_INTERVAL; // [CheckPath.md#interval-growth]
  const bool repeats = previous && previous->result == result;
  const std::lock_guard<std::mutex> lock(drive_check_cache_mutex_);
  drive_check_cache_[cache_key] = {
      result, last_refusal,
      next_check_interval(previous_interval, repeats, result),
      std::chrono::steady_clock::now()};
  return result;
}

fsu::FileInfoResult
CheckPath::refusal(const std::wstring &source,
                   const std::wstring &dest) const // [CheckPath.md#refusal]
{
  std::lock_guard<std::mutex> lock(drive_check_cache_mutex_);
  const auto cached = drive_check_cache_.find(source + L"|" + dest);
  return cached == drive_check_cache_.end() ? fsu::FileInfoResult::OK
                                            : cached->second.refusal;
}

wstring root_name(const wstring &path)
{
  log_debug(L"root_name: " + path);
  if (path_contains_volume_name(path)) {
    const auto open_parenthesis_pos = path.find(L'(');
    const auto close_parenthesis_pos = path.find(L')');
    if (close_parenthesis_pos == wstring::npos)
      throw std::runtime_error(translation::translate_utf8("invalid_path") +
                               wstring_to_string(path));
    return path.substr(open_parenthesis_pos + 1,
                       close_parenthesis_pos - open_parenthesis_pos - 1);
  }
  const wstring retval = fs::path(path).root_name().wstring();
  log_debug(L"root_name returns: " + retval);
  return retval;
}

std::wstring without_volume_spec(const std::wstring &path)
{
  log_debug(L"without_volume_spec: " + path);
  if (!path_contains_volume_name(path)) // [CheckPath.md#volume-spec-stripping]
    return path;
  const auto close_parenthesis_pos = path.find(L')');
  if (close_parenthesis_pos == wstring::npos)
    return path;
  return root_name(path) + path.substr(close_parenthesis_pos + 1);
}

} // namespace AFS_Core

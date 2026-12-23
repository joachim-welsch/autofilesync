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
#include <string>
#include <filesystem>
#ifdef WIN32
#include <Windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#include <cerrno>
#endif
#include <atomic>
#include <stop_token>
module afs_core.sync_arbiter;
import afs_core.config;
import afs_core.user_object;
import utilities.logging;
import utilities.stop_wait;
import utilities.translation;

namespace AFS_Core {

namespace {
constexpr auto POLL_INTERVAL = std::chrono::milliseconds(200);
constexpr auto FOREGROUND_WAIT_LIMIT = std::chrono::seconds(60);

#ifdef _TEST
constexpr bool TEST_SCOPE = true; // [SyncArbiter.md#TEST_SCOPE]
#else
constexpr bool TEST_SCOPE = false;
#endif
std::atomic_bool private_scope = TEST_SCOPE;

#ifdef WIN32
std::wstring event_name(SyncRole role)
{
  const std::wstring name =
      role == SyncRole::Foreground
          ? L"AutoFileSyncForegroundSync"
          : L"AutoFileSyncBackgroundSync"; // [UserObject.md#userobject]
  return private_scope ? name + L"Test" : name;
}
#else
std::filesystem::path lock_dir() // [SyncArbiter.md#per-user-lock-path]
{
  const std::filesystem::path dir =
      std::filesystem::path(Config::get_root_pathname()).parent_path();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  return dir;
}

std::string lock_path(SyncRole role)
{
  const std::string suffix =
      role == SyncRole::Foreground ? "foreground" : "background";
  if (private_scope)
    return (std::filesystem::temp_directory_path() /
            ("autofilesync-" + std::to_string(getuid()) + "-test-" + suffix +
             ".lock"))
        .string(); // [SyncArbiter.md#TEST_SCOPE]
  return (lock_dir() / ("sync-" + suffix + ".lock")).string();
}
#endif

SyncRole other_role(SyncRole role)
{
  return role == SyncRole::Foreground ? SyncRole::Background
                                      : SyncRole::Foreground;
}
} // namespace

void SyncArbiter::publish_active()
{
#ifdef WIN32
  active_event_ = userobject::create_event(event_name(role_));
  if (active_event_ == nullptr)
    log_warning(translation::translate("arbiter_announce_failed"),
                std::to_wstring(GetLastError()));
#else
  active_lock_fd_ = open(lock_path(role_).c_str(), O_RDWR | O_CREAT, 0600);
  if (active_lock_fd_ < 0) {
    log_warning(translation::translate("arbiter_lock_file_failed"),
                std::to_wstring(errno));
    return;
  }
  if (flock(active_lock_fd_, LOCK_EX | LOCK_NB) != 0)
    log_warning(translation::translate("arbiter_own_lock_taken"));
#endif
}

void SyncArbiter::withdraw_active()
{
#ifdef WIN32
  if (active_event_ != nullptr) {
    CloseHandle(active_event_);
    active_event_ = nullptr;
  }
#else
  if (active_lock_fd_ >= 0) {
    flock(active_lock_fd_, LOCK_UN);
    close(active_lock_fd_);
    active_lock_fd_ = -1;
  }
#endif
}

bool SyncArbiter::other_side_active() const
{
#ifdef WIN32
  return userobject::event_exists(event_name(other_role(role_)));
#else
  const int other =
      open(lock_path(other_role(role_)).c_str(), O_RDWR | O_CREAT, 0600);
  if (other < 0)
    return false;
  const bool free = flock(other, LOCK_EX | LOCK_NB) == 0;
  if (free)
    flock(other, LOCK_UN);
  close(other);
  return !free;
#endif
}

void SyncArbiter::use_private_scope() { private_scope = true; }

bool SyncArbiter::acquire(std::stop_token abort)
{
  if (held_)
    return true;
  if (role_ == SyncRole::Background) {
    while (!abort.stop_requested()) {
      publish_active();
      if (!other_side_active()) {
        held_ = true;
        return true;
      }
      withdraw_active();
      stop_wait::passed(abort, POLL_INTERVAL); // [SyncArbiter.md#acquire]
    }
    return false;
  }
  publish_active();
  const auto deadline =
      std::chrono::steady_clock::now() + FOREGROUND_WAIT_LIMIT;
  while (other_side_active()) {
    if (abort.stop_requested()) {
      withdraw_active();
      return false;
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      log_warning(translation::translate("arbiter_service_not_releasing"));
      break;
    }
    stop_wait::passed(abort, POLL_INTERVAL);
  }
  held_ = true;
  return true;
}

bool SyncArbiter::yield_requested() const // [SyncArbiter.md#yield_requested]
{
  return held_ && role_ == SyncRole::Background && other_side_active();
}

void SyncArbiter::release()
{
  if (!held_)
    return;
  withdraw_active();
  held_ = false;
}

SyncArbiter::~SyncArbiter() { release(); }

} // namespace AFS_Core

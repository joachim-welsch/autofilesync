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
#include <atomic>
#include <cstdint>
#include <memory>
#include <utility>
#include <UtilitiesConfig.h>
#include <string>
#include <mutex>
#include <chrono>
#include <map>
#include <vector>
#include <fstream>
#ifdef _WXWIDGETS
#include <wx/app.h>
#endif
export module afs_core.synchronize:controler;
export import afs_core.sync_progress;
export import afs_core.sync_plan;
export import afs_core.global;
export import utilities.logging;

export namespace AFS_Core {

class Synchronize;

enum class SyncCtrlState { Waiting, SyncActive, SyncFinished };

class SyncControler {
  using SyncCtrlPtr = std::unique_ptr<SyncControler>;

  static SyncCtrlPtr instance_;
  Synchronize *synchronize_ = nullptr;
  std::atomic<SyncCtrlState> state_ = SyncCtrlState::Waiting;
  std::size_t count_files_ = 0;
  SyncPlan plan_; // [SyncControler.md#plan_]
  std::vector<UnreachableItem> unreachable_;
  std::vector<LogMessage> notes_; // [Synchronize.md#notes]

protected:
  void set_sync_finished();
  SyncControler() = default;

public:
  ~SyncControler() = default;
  static SyncControler &instance();
  [[nodiscard]] bool
  start_sync(SyncType sync_type,
             bool mass_deletion_approved =
                 false); // [Synchronize.md#mass-deletion-approved]
  void request_stop();
  void stop_sync();
  bool sync_finished() const;
  void reset_state();
  void destroy_synchronize();
  ProgressSnapshot progress() const; // [SyncProgress.md#SyncProgress]
  void count_files(std::size_t);
  std::size_t count_files() const;
  void plan(SyncPlan plan) { plan_ = std::move(plan); }
  SyncPlan take_plan() { return std::exchange(plan_, SyncPlan()); }
  void unreachable(std::vector<UnreachableItem> items)
  {
    unreachable_ = std::move(items);
  }
  std::vector<UnreachableItem> take_unreachable()
  {
    return std::exchange(unreachable_, {});
  }
  void notes(std::vector<LogMessage> notes)
  {
    notes_ = std::move(notes);
  } // [Synchronize.md#notes]
  std::vector<LogMessage> take_notes() { return std::exchange(notes_, {}); }
  friend class Synchronize;
};

inline void SyncControler::count_files(std::size_t count_files)
{
  count_files_ = count_files;
}

inline std::size_t SyncControler::count_files() const { return count_files_; }

inline void SyncControler::reset_state() { state_ = SyncCtrlState::Waiting; }

} // namespace AFS_Core

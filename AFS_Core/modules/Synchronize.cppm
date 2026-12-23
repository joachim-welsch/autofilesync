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

#include <memory>
#include <string>
#include <thread>
#include <atomic>
#include <set>
#include <map>
#include <chrono>
#include <mutex>
#include <condition_variable>
#include <UtilitiesConfig.h>
#include <exception>
#include <stack>
#include <cstdint>
#include <utility>
#include <vector>
#include <fstream>
#include <functional>
#include <optional>
#include <stop_token>
#include <deque>
#include <list>
#ifdef _WXWIDGETS
#include <wx/app.h>
#endif
export module afs_core.synchronize;
export import :controler;
export import afs_core.config;
export import afs_core.change_watcher;
export import afs_core.check_path;
export import afs_core.sync_arbiter;
export import afs_core.sync_plan;
export import afs_core.global;
export import utilities.logging;
export import afs_core.sync_item;
export import afs_core.copy_log;
export import utilities.worker_pool;
export import utilities.segmented_transfer;

export namespace AFS_Core {

class Synchronize {
  static std::unique_ptr<Synchronize> owned_; // [Synchronize.md#owned_]
  static std::atomic<Synchronize *> this_;
  std::atomic<SyncType> sync_type_;
  std::atomic<std::size_t> count_files_{0}; // [Synchronize.md#count_files_]
  SyncControler *sync_controler_ = nullptr;
  std::jthread thread_;
  std::stop_source stop_request_; // [Synchronize.md#stop_request_]
  SyncProgress progress_;         // [Synchronize.md#progress_]
  CheckPath check_path_;
  std::mutex cv_mutex_;
  std::condition_variable_any cv_;       // [Synchronize.md#round-wait]
  SyncRole role_ = SyncRole::Foreground; // [Synchronize.md#role_]
  bool mass_deletion_approved_ =
      false; // [Synchronize.md#mass-deletion-approved]
  SyncArbiter arbiter_{SyncRole::Foreground};
  SyncPlan plan_;                            // [Synchronize.md#preview]
  std::vector<UnreachableItem> unreachable_; // [Synchronize.md#unreachable_]
  std::vector<LogMessage> notes_;            // [Synchronize.md#notes]
  std::unique_ptr<ChangeWatcher> watcher_;   // [Synchronize.md#watcher_]
  std::string device_filter_;                // [Synchronize.md#device-filter]
  std::atomic_bool finished_{false};         // [Synchronize.md#finished]
#ifdef _TEST
  std::atomic<int> loop_iterations_{
      0}; // counts do-while passes of operator()(), for race regression tests
#endif

  struct SshTargetDir {
    std::wstring target;
    bool is_dir;
    std::chrono::steady_clock::time_point checked;
  };
  struct GenerationsPruned {
    uint16_t limit;
    std::chrono::steady_clock::time_point at;
  };
  struct ItemMemory { // [Synchronize.md#item-memory]
    bool reachable = true;
    std::optional<std::size_t> known_files; // [Synchronize.md#sync-state]
    std::optional<GenerationsPruned>
        pruned; // [Synchronize.md#prune_generations]
    std::optional<SshTargetDir> ssh_target_dir;
    std::chrono::steady_clock::time_point
        started{}; // [Synchronize.md#taking-turns]
  };
  struct ItemOutcome { // [Synchronize.md#item-outcome]
    std::size_t files = 0;
    SyncPlan plan;
    std::vector<UnreachableItem> unreachable;
    std::vector<LogMessage> notes;
  };
  struct ItemRun { // [Synchronize.md#item-run]
    SyncItem item;
    ItemMemory *memory;
    ItemOutcome outcome;
    std::size_t lane = SyncProgress::NO_LANE; // [Synchronize.md#progress_]
  };
  class CurrentRun;
  class OpenLane;
  class OnWorker;
  unsigned free_streams(const std::string &account);
  std::map<std::wstring, ItemMemory> memory_; // [Synchronize.md#item-memory]
  std::mutex notes_mutex_;                    // [Synchronize.md#notes]
  std::mutex pass_mutex_;                     // [Synchronize.md#parallel-pass]
  std::condition_variable item_done_;
  std::vector<ItemRun *> running_;
  std::list<ItemRun> under_way_;        // [Synchronize.md#continuous-rounds]
  std::atomic<unsigned> ended_runs_{0}; // [Synchronize.md#round-wait]
  unsigned seen_ended_runs_ = 0;
  bool parallel_ = false;            // [Synchronize.md#wanted]
  std::unique_ptr<WorkerPool> pool_; // [Synchronize.md#pool_]
#ifdef _TEST
  using ItemHook = std::function<void(const std::wstring &)>;
  static ItemHook item_start_hook_; // [Synchronize.md#test-hooks]
  std::atomic<int> running_items_{0};
  std::atomic<int> most_running_items_{0};
  std::atomic<int> started_items_{0};
#endif

  bool has_controler() const;
  bool is_ssh_target_dir(const std::wstring &target, ItemMemory &memory);
  bool touches_nothing() const
  {
    return sync_type_ == SyncType::CountFiles ||
           sync_type_ == SyncType::Preview;
  }
  void sync_items();
  std::vector<ItemRun> runs_of_this_pass(); // [Synchronize.md#item-run]
  bool wanted(const SyncItem &i);           // [Synchronize.md#wanted]
  void run_in_turn(std::vector<ItemRun> &runs);
  void run_on_workers(std::vector<ItemRun> &runs,
                      unsigned workers); // [Synchronize.md#parallel-pass]
  void start_admitted(std::vector<ItemRun> &runs,
                      std::deque<std::size_t> &waiting);
  std::vector<SyncItem> running_items() const;
  void start(ItemRun &run);
  void run_on_worker(ItemRun &run); // [Synchronize.md#worker-exceptions]
  void item_finished(ItemRun &run);
  void pass(); // [Synchronize.md#parallel-pass]
  bool in_rounds(unsigned workers) const;
  [[nodiscard]] bool
  round(unsigned workers); // [Synchronize.md#continuous-rounds]
  void collect_ended();
  bool under_way(const std::wstring &name) const;
  std::vector<SyncItem> due_items(); // [Synchronize.md#taking-turns]
  void start_due(unsigned workers);
  void wait_for_round();           // [Synchronize.md#round-wait]
  void end_rounds();               // [Synchronize.md#rounds-end]
  void use_pool(unsigned workers); // [Synchronize.md#pool_]
  void run_item(ItemRun &run);     // [Synchronize.md#test-hooks]
  void pass_item(ItemRun &run);
  void collect(ItemOutcome &outcome); // [Synchronize.md#item-outcome]
  void watch_items();                 // [Synchronize.md#watcher_]
  bool due(const SyncItem &i);        // [Synchronize.md#due]
  void run_sync_item(ItemRun &run);
  void report_unreachable(ItemRun &run);
  void run_reachable_item(ItemRun &run);
  void prune_generations(ItemRun &run); // [Synchronize.md#prune_generations]
  bool
  write_protected(const SyncItem &i) const; // [Synchronize.md#write-protected]
  void report_protected(const char *message_id, const std::wstring &path)
      const; // [Synchronize.md#write-protected]
  bool
  target_vanished(const SyncItem &i) const; // [Synchronize.md#vanished-target]
  void
  pass_aborted(const std::wstring &reason); // [Synchronize.md#pass-aborted]
  void report_sync_item(ItemRun &run);      // [Synchronize.md#record_last_run]
  LastRun last_run_of(const ItemRun &run, const SyncReport &report) const;
#ifdef _TEST
public:
#endif
  [[nodiscard]] bool pause_elapsed(const SyncItem &);
  bool path_exists(const std::wstring &pathname) const;
  Synchronize() = default;
  Synchronize(SyncType sync_type, SyncControler *sc = nullptr,
              SyncRole role = SyncRole::Foreground,
              bool mass_deletion_approved = false,
              const std::string &device_filter = {});
  std::optional<std::string>
  device_item(const SyncItem &i) const; // [Synchronize.md#device-items]
  bool stop_requested() const;
  static void stop(); // [Synchronize.md#stop]
protected:
  std::size_t count_files() const;
#ifdef _TEST
public:
  static void start();
#endif
  void operator()();

public:
  static Synchronize *create(SyncType sync_type, SyncControler *sc = nullptr,
                             SyncRole role = SyncRole::Foreground,
                             bool mass_deletion_approved = false,
                             const std::string &device_filter =
                                 {}); // [Synchronize.md#mass-deletion-approved]
  static void
  wake(); // [Synchronize.md#device-items] a serving phone need not wait for the tick
  bool finished() const { return finished_; } // [Synchronize.md#finished]
  static bool has_instance();
  static Synchronize &instance();
  static void destroy();
  virtual ~Synchronize();

#ifdef _TEST
  void start_logging(LogLevel, const std::wstring &lfname);
  int loop_iterations() const { return loop_iterations_; }
  static void on_item_start(ItemHook hook); // [Synchronize.md#test-hooks]
  int most_running_items() const { return most_running_items_; }
  int started_items() const { return started_items_; }
  std::size_t counted_files() const { return count_files_; }
  const std::vector<UnreachableItem> &unreachable() const
  {
    return unreachable_;
  } // the hand-off to the controller is wx-only, tests read it here
  const SyncPlan &plan() const { return plan_; } // same reason
  const std::vector<LogMessage> &notes() const { return notes_; }
#endif
  static void report_file(const std::wstring &file,
                          uint64_t size);          // [Synchronize.md#progress_]
  static void report_copied_bytes(uint64_t bytes); // [Synchronize.md#progress_]
  static SegmentedTransfer::Helpers
  stream_helpers(const std::string &account); // [Synchronize.md#stream-helpers]
  static void note(LogLevel level,
                   const std::wstring &text); // [Synchronize.md#notes]
  ProgressSnapshot progress() const { return progress_.snapshot(); }
  SyncControler &sync_controler() const;
  static bool stopping();                // [Synchronize.md#StopScope]
  static std::stop_token current_stop(); // [Synchronize.md#StopScope]
  class StopScope {                      // [Synchronize.md#StopScope]
    std::stop_token stop_;
    const std::stop_token *previous_;

  public:
    explicit StopScope(std::stop_token stop);
    ~StopScope();
    StopScope(const StopScope &) = delete;
    StopScope &operator=(const StopScope &) = delete;
  };
  friend class SyncControler;
};

inline bool Synchronize::stop_requested() const
{
  return stop_request_.stop_requested();
}

} // namespace AFS_Core

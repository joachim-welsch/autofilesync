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
#ifdef _WXWIDGETS
#ifdef WIN32
#include <Windows.h>
#include <tchar.h>
#include <wincon.h>
#endif
#endif
#include <string>
#include <iostream>
#include <fstream>
#include <chrono>
#include <sstream>
#include <filesystem>
#include <utility>
#include <mutex>
#include <memory>
#include <thread>
#include <atomic>
#include <set>
#include <map>
#include <condition_variable>
#include <exception>
#include <stack>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <iterator>
#include <numeric>
#include <deque>
#include <functional>
#include <optional>
#include <stop_token>
#ifdef _WXWIDGETS
#include <wx/app.h>
#endif
module afs_core.synchronize;
import afs_core.parallel_sync;
import utilities.worker_pool;
import afs_core.device_link;
import afs_core.config;
import afs_core.sync_item;
import afs_core.sftp_connection;
import afs_core.sync_file_ssh;
import afs_core.sync_file;
import afs_core.sync_state;
import afs_core.item_status;
import afs_core.bin_cleanup;
import afs_core.generations;
import afs_core.target_encryption;
import afs_core.sync_tree;
import afs_core.sync_dir;
import afs_core.copy_log;
import afs_core.global;
import utilities.str_util;
import utilities.logging;
import utilities.mounted_drives;
import utilities.translation;
import utilities.filesystem_util;

namespace AFS_Core {

using namespace util;
namespace fs = std::filesystem;
using std::wstring;

std::atomic<Synchronize *> Synchronize::this_ = nullptr;

bool Synchronize::has_instance() { return this_.load() != nullptr; }

namespace {
thread_local const std::stop_token *own_stop =
    nullptr; // [Synchronize.md#StopScope]

const std::stop_token &stopped_token() // [Synchronize.md#StopScope]
{
  static const std::stop_token token = [] {
    std::stop_source source;
    source.request_stop();
    return source.get_token();
  }();
  return token;
}
#ifdef _TEST
std::stop_source test_stop; // [Synchronize.md#test-hooks]
thread_local std::optional<Synchronize::StopScope> test_scope;
void stop_test_transfers() { test_stop.request_stop(); }
#else
void stop_test_transfers() {}
#endif
} // namespace

class Synchronize::CurrentRun { // [Synchronize.md#item-run]
  static thread_local ItemRun *run_;

public:
  explicit CurrentRun(ItemRun &run) { run_ = &run; }
  ~CurrentRun() { run_ = nullptr; }
  CurrentRun(const CurrentRun &) = delete;
  CurrentRun &operator=(const CurrentRun &) = delete;
  static ItemRun *get() { return run_; }
};
thread_local Synchronize::ItemRun *Synchronize::CurrentRun::run_ = nullptr;

class Synchronize::OpenLane { // [Synchronize.md#progress_]
  SyncProgress &progress_;
  ItemRun &run_;

public:
  OpenLane(SyncProgress &progress, ItemRun &run)
      : progress_(progress), run_(run)
  {
    run_.lane = progress_.open(run_.item.name());
  }
  ~OpenLane() { progress_.close(run_.lane, run_.outcome.files); }
  OpenLane(const OpenLane &) = delete;
  OpenLane &operator=(const OpenLane &) = delete;
};

class Synchronize::OnWorker { // [Synchronize.md#stream-helpers]
  static thread_local bool on_worker_;

public:
  OnWorker() { on_worker_ = true; }
  ~OnWorker() { on_worker_ = false; }
  OnWorker(const OnWorker &) = delete;
  OnWorker &operator=(const OnWorker &) = delete;
  static bool here() { return on_worker_; }
};

thread_local bool Synchronize::OnWorker::on_worker_ = false;

static_assert(parallel_sync::MAX_WORKERS <=
              SyncProgress::LANES); // [SyncProgress.md#lanes]

#ifdef _TEST
Synchronize::ItemHook Synchronize::item_start_hook_;

void Synchronize::on_item_start(ItemHook hook) // [Synchronize.md#test-hooks]
{
  item_start_hook_ = std::move(hook);
}
#endif

Synchronize::StopScope::StopScope(std::stop_token stop)
    : stop_(std::move(stop)), previous_(std::exchange(own_stop, &stop_))
{
}

Synchronize::StopScope::~StopScope() { own_stop = previous_; }

std::stop_token Synchronize::current_stop()
{
  return own_stop != nullptr ? *own_stop : stopped_token();
}

bool Synchronize::stopping()
{
  return current_stop().stop_requested() ||
         sync_abandoned(); // [CopyLog.md#abandon]
}

Synchronize &Synchronize::instance()
{
  log_debug(L"Synchronize::instance()");
  Synchronize *inst = this_.load();
  if (inst == nullptr)
    throw std::runtime_error(translation::translate_utf8("no_sync_active"));
  return *inst;
}

Synchronize::Synchronize(SyncType sync_type, SyncControler *sc, SyncRole role,
                         bool mass_deletion_approved,
                         const std::string &device_filter)
    : sync_type_(sync_type), sync_controler_(sc), role_(role),
      mass_deletion_approved_(mass_deletion_approved), arbiter_(role),
      device_filter_(device_filter)
{
  thread_ = std::jthread([this] { (*this)(); });
}

void Synchronize::destroy()
{
  log_debug(L"Synchronize::destroy()");
  Synchronize *inst = this_.load();
  if (inst != nullptr) {
    delete inst;
    this_.store(nullptr);
  }
}

Synchronize *Synchronize::create(SyncType sync_type, SyncControler *sc,
                                 SyncRole role, bool mass_deletion_approved,
                                 const std::string &device_filter)
{
  log_debug(L"Synchronize::create()");
  Synchronize *retval = new Synchronize(sync_type, sc, role,
                                        mass_deletion_approved, device_filter);
  this_.store(retval);
  return retval;
}

bool Synchronize::has_controler() const { return sync_controler_ != nullptr; }

Synchronize::~Synchronize()
{
  log_debug(L"Synchronize::~Synchronize()");
  stop_request_.request_stop();
  cv_.notify_all();
  if (thread_.joinable())
    thread_.join();
  this_.store(nullptr);
  log_debug(L"Synchronize::~Synchronize() complete");
}

#ifdef _TEST
namespace {
const std::wstring TEST_LOG_FILE =
    (std::filesystem::temp_directory_path() / "autofilesync_test.log")
        .wstring();
std::once_flag remove_test_flag;
void remove_test_file() { std::filesystem::remove(TEST_LOG_FILE); }
} // namespace

void Synchronize::start_logging(LogLevel llevel, const wstring &lfname)
{
  std::call_once(remove_test_flag, remove_test_file);
  Logging::instance().set_log_file_path_name(lfname.empty() ? TEST_LOG_FILE
                                                            : lfname);
  Logging::instance().set_log_level(llevel);
}
#endif

void Synchronize::stop()
{
  log_debug(L"Synchronize::stop()");
  if (has_instance()) {
    instance().stop_request_.request_stop();
    instance().cv_.notify_all();
  }
  stop_test_transfers();
}
#ifdef _TEST
void Synchronize::start()
{
  log_debug(L"Synchronize::start()");
  test_scope.reset();
  test_stop = std::stop_source();
  test_scope.emplace(test_stop.get_token());
}
#endif
void Synchronize::report_file(const std::wstring &file,
                              uint64_t size) // [Synchronize.md#progress_]
{
  Synchronize *inst = this_.load();
  if (const ItemRun *run = CurrentRun::get(); inst != nullptr && run != nullptr)
    inst->progress_.file(run->lane, file, size, run->outcome.files);
}

void Synchronize::report_copied_bytes(
    uint64_t bytes) // [Synchronize.md#progress_]
{
  Synchronize *inst = this_.load();
  if (const ItemRun *run = CurrentRun::get(); inst != nullptr && run != nullptr)
    inst->progress_.copied(run->lane, bytes);
}

std::size_t Synchronize::count_files() const { return count_files_; }

bool Synchronize::pause_elapsed(const SyncItem &si)
{
  bool retval = std::chrono::steady_clock::now() >=
                (si.last_sync() + std::chrono::seconds(si.sync_cycle()));
  std::wstringstream sout;
  sout << L"Synchronize::pause_elapsed() for " << si.name() << L": "
       << std::boolalpha << retval;
  log_debug(sout.str());
  if (!retval) {
    log_debug("now: ", std::chrono::steady_clock::now());
    log_debug("last_sync: ", si.last_sync());
  }
  return retval;
}

bool Synchronize::path_exists(const std::wstring &pathname) const
{
  log_debug(L"path_exists()");
  std::error_code ec;
  return fs::exists(pathname, ec);
}

SyncControler &Synchronize::sync_controler() const { return *sync_controler_; }

bool Synchronize::is_ssh_target_dir(const std::wstring &target,
                                    ItemMemory &memory)
{
  const auto now = std::chrono::steady_clock::now();
  const std::optional<SshTargetDir> &known = memory.ssh_target_dir;
  if (known && known->target == target &&
      now - known->checked < std::chrono::seconds(60))
    return known->is_dir;
  const bool is_dir = ssh_is_directory(target);
  memory.ssh_target_dir = {target, is_dir, now};
  return is_dir;
}

namespace {
constexpr std::chrono::seconds SETTLE_TIME{2}; // [Synchronize.md#due]
constexpr std::chrono::seconds WATCHED_SCAN_INTERVAL{600};
constexpr std::chrono::hours GENERATIONS_PRUNE_INTERVAL{
    1}; // [Synchronize.md#prune_generations]

bool follows_links(const SyncItem &item) // [SyncBase.md#follows_links]
{
  return item.symlink_mode() == SymlinkMode::Follow && !item.two_way_sync() &&
         !item.del_aftercopy();
}

void watch_side(std::vector<WatchedDir> &dirs, const SyncItem &item,
                const wstring &side, bool ssh,
                bool follow_links) // [Synchronize.md#watcher_]
{
  if (ssh)
    return;
  const fs::path path = without_volume_spec(side);
  dirs.push_back(
      {item.name(),
       item.sync_item_type() == SyncItemType::File ? path.parent_path() : path,
       item.sync_item_type() == SyncItemType::Tree, follow_links});
#ifndef __linux__
  if (follow_links &&
      item.sync_item_type() ==
          SyncItemType::Tree) // [ChangeWatcher.md#directories_behind_links]
    for (const fs::path &linked : directories_behind_links(path))
      dirs.push_back({item.name(), linked, true, false});
#endif
}
} // namespace

void Synchronize::watch_items() // [Synchronize.md#watcher_]
{
  if (!ChangeWatcher::available())
    return;
  std::vector<WatchedDir> dirs;
  for (const SyncItem &i : Config::instance().syncitems()) {
    if (!i.enabled() || !i.watch_changes())
      continue;
    watch_side(dirs, i, i.source(), i.ssh_source(),
               follows_links(i)); // [ChangeWatcher.md#followed-links]
    watch_side(dirs, i, i.target(), i.ssh_target(), false);
  }
  if (dirs.empty())
    return;
  watcher_ = std::make_unique<ChangeWatcher>(dirs);
  for (const WatchedDir &dir : dirs)
    if (watcher_->watching(dir.item))
      log_info(translation::translate("watching_changes",
                                      {dir.item, dir.dir.wstring()}));
}

bool Synchronize::due(const SyncItem &i) // [Synchronize.md#due]
{
  if (!watcher_ || !watcher_->watching(i.name()))
    return pause_elapsed(i);
  const auto now = std::chrono::steady_clock::now();
  const std::optional<ChangeWatcher::TimePoint> change =
      watcher_->last_change(i.name());
  if (change && now - *change >= SETTLE_TIME)
    return true;
  return now >= i.last_sync() + WATCHED_SCAN_INTERVAL;
}

bool Synchronize::wanted(const SyncItem &i) // [Synchronize.md#wanted]
{
  log_debug(L"Synchronize::wanted: ", i.name());
  if (!i.enabled())
    return false;
  if (sync_type_ == SyncType::Continuous &&
      !i.schedule().allows(
          std::chrono::system_clock::now())) // [Synchronize.md#schedule]
    return false;
  std::string device_id;
  if (device_item(i, device_id)) // [Synchronize.md#device-items]
    return DeviceLink::instance().serving(device_id);
  return sync_type_ == SyncType::Preview ||
         due(i); // [Synchronize.md#preview-ignores-the-pause]
}

void Synchronize::pass_item(ItemRun &run)
{
  const SyncItem &i = run.item;
  log_debug(L"Synchronize::pass_item() Start of ", i.name());
  const CurrentRun current(run);
  const OpenLane lane(progress_, run);
  SyncPlanGuard guard(sync_type_ == SyncType::Preview
                          ? &run.outcome.plan
                          : nullptr); // [Synchronize.md#preview]
  [[maybe_unused]] SshSessionScope
      ssh_sessions; // [Synchronize.md#ssh-sessions]
#ifdef _TEST
  if (item_start_hook_) // [Synchronize.md#test-hooks]
    item_start_hook_(i.name());
#endif
  const auto pass_start = std::chrono::steady_clock::now();
  if (touches_nothing()) // [Synchronize.md#no-proof-for-counting-passes]
    run_sync_item(run);
  else
    report_sync_item(run);
  count_files_ += run.outcome.files; // [Synchronize.md#count_files_]
  if (watcher_)
    watcher_->clear(
        i.name(),
        pass_start); // [Synchronize.md#due] a change during the pass leads to one more pass
  std::string device_id;
  if (!touches_nothing() && device_item(i, device_id))
    DeviceLink::instance().item_passed(device_id, i.name());
}

bool Synchronize::device_item(const SyncItem &i, std::string &device_id)
    const // [Synchronize.md#device-items]
{
  for (const SyncPath *side : {i.source_path(), i.target_path()}) {
    const auto *ssh = dynamic_cast<const SshPath *>(side);
    const auto device =
        ssh ? Config::instance().find_device(ssh->account().name())
            : std::nullopt;
    if (device && !device->computer()) { // [Synchronize.md#computer-items]
      device_id = device->id;
      return true;
    }
  }
  return false;
}

void Synchronize::wake()
{
  if (Synchronize *inst = this_.load())
    inst->cv_.notify_all();
}

std::vector<Synchronize::ItemRun>
Synchronize::runs_of_this_pass() // [Synchronize.md#item-run]
{
  std::vector<ItemRun> runs;
  for (const SyncItem &i : Config::instance().syncitems()) {
    std::string device_id;
    if (!device_filter_.empty() &&
        (!device_item(i, device_id) || device_id != device_filter_))
      continue;                  // [Synchronize.md#device-filter]
    if (parallel_ && !wanted(i)) // [Synchronize.md#wanted]
      continue;
    runs.push_back({i, &memory_.try_emplace(i.name()).first->second, {}});
  }
  return runs;
}

void Synchronize::run_in_turn(std::vector<ItemRun> &runs)
{
  for (ItemRun &run : runs) {
    if (stop_requested())
      break;
    if (wanted(run.item)) // [Synchronize.md#wanted]
      run_item(run);
  }
}

void Synchronize::run_item(ItemRun &run) // [Synchronize.md#test-hooks]
{
#ifdef _TEST
  ++started_items_;
  const int now = ++running_items_;
  int most = most_running_items_.load();
  while (most < now && !most_running_items_.compare_exchange_weak(most, now))
    ;
#endif
  pass_item(run);
#ifdef _TEST
  --running_items_;
#endif
}

void Synchronize::use_pool(unsigned workers) // [Synchronize.md#pool_]
{
  if (!pool_ || pool_->size() != workers)
    pool_ = std::make_unique<WorkerPool>(workers);
}

std::vector<SyncItem> Synchronize::running_items() const
{
  std::vector<SyncItem> items;
  for (const ItemRun *run : running_)
    items.push_back(run->item);
  return items;
}

void Synchronize::start(ItemRun &run)
{
  run.memory->started = std::chrono::steady_clock::now();
  running_.push_back(&run);
  pool_->submit([this, &run] { run_on_worker(run); });
}

void Synchronize::run_on_worker(
    ItemRun &run) // [Synchronize.md#worker-exceptions]
{
  const LogContext context(run.item.name()); // [Synchronize.md#log-context]
  const OnWorker on_worker;
  const StopScope scope(
      stop_request_.get_token()); // [Synchronize.md#StopScope]
  try {
    run_item(run);
  } catch (const std::exception &ex) {
    pass_aborted(string_to_wstring(ex.what()));
  } catch (...) {
    pass_aborted(translation::translate("unknown_error"));
  }
  item_finished(run);
}

void Synchronize::item_finished(ItemRun &run)
{
  {
    const std::lock_guard<std::mutex> lock(pass_mutex_);
    std::erase(running_, &run);
    item_done_.notify_all(); // [Synchronize.md#notify-under-the-lock]
  }
  const std::lock_guard<std::mutex> lock(cv_mutex_);
  ++ended_runs_;
  cv_.notify_all(); // [Synchronize.md#round-wait]
}

unsigned Synchronize::free_streams(const std::string &account)
{
  if (pool_->queued()) // [WorkerPool.md#queued]
    return 0;
  const std::lock_guard<std::mutex> lock(pass_mutex_);
  return parallel_sync::free_streams(running_items(), account);
}

SegmentedTransfer::Helpers Synchronize::stream_helpers(
    const std::string &account) // [Synchronize.md#stream-helpers]
{
  Synchronize *inst = this_.load();
  if (inst == nullptr || !OnWorker::here())
    return {};
  return {inst->pool_.get(), {}, [inst, account] {
            return inst->free_streams(account);
          }};
}

void Synchronize::start_admitted(std::vector<ItemRun> &runs,
                                 std::deque<std::size_t> &waiting)
{
  for (auto next = waiting.begin();
       next != waiting.end() && running_.size() < pool_->size();) {
    if (!parallel_sync::admits(running_items(), runs[*next].item)) {
      ++next;
      continue;
    }
    start(runs[*next]);
    next = waiting.erase(next);
  }
}

void Synchronize::run_on_workers(
    std::vector<ItemRun> &runs,
    unsigned workers) // [Synchronize.md#parallel-pass]
{
  use_pool(workers);
  std::deque<std::size_t> waiting(runs.size());
  std::iota(waiting.begin(), waiting.end(), std::size_t{0});
  std::unique_lock<std::mutex> lock(pass_mutex_);
  while (true) {
    if (!stop_requested())
      start_admitted(runs, waiting);
    if (running_.empty())
      break;
    const std::size_t under_way = running_.size();
    item_done_.wait(lock, [&] { return running_.size() < under_way; });
  }
}

bool Synchronize::under_way(const wstring &name) const
{
  return std::ranges::any_of(under_way_, [&name](const ItemRun &run) {
    return run.item.name() == name;
  });
}

void Synchronize::collect_ended() // [Synchronize.md#continuous-rounds]
{
  std::vector<ItemRun *> running;
  {
    const std::lock_guard<std::mutex> lock(pass_mutex_);
    running = running_;
  }
  for (auto run = under_way_.begin(); run != under_way_.end();) {
    if (std::ranges::find(running, &*run) != running.end()) {
      ++run;
      continue;
    }
    collect(run->outcome);
    run = under_way_.erase(run);
  }
}

std::vector<SyncItem> Synchronize::due_items() // [Synchronize.md#taking-turns]
{
  std::vector<SyncItem> items;
  for (const SyncItem &i : Config::instance().syncitems()) {
    std::string device_id;
    if (!device_filter_.empty() &&
        (!device_item(i, device_id) || device_id != device_filter_))
      continue; // [Synchronize.md#device-filter]
    if (!under_way(i.name()) && wanted(i))
      items.push_back(i);
  }
  std::ranges::stable_sort(items, {}, [this](const SyncItem &i) {
    return memory_.try_emplace(i.name()).first->second.started;
  });
  return items;
}

void Synchronize::start_due(unsigned workers)
{
  if (under_way_.empty())
    use_pool(workers); // [Synchronize.md#pool_]
  const std::vector<SyncItem> items = due_items();
  const std::lock_guard<std::mutex> lock(pass_mutex_);
  for (const SyncItem &i : items) {
    if (running_.size() >= pool_->size())
      break;
    if (!parallel_sync::admits(running_items(), i))
      continue;
    under_way_.push_back({i, &memory_.try_emplace(i.name()).first->second, {}});
    start(under_way_.back());
  }
}

bool Synchronize::round(unsigned workers) // [Synchronize.md#continuous-rounds]
{
  collect_ended();
  if (role_ == SyncRole::Background && under_way_.empty())
    arbiter_.release(); // [Synchronize.md#yield-to-the-program]
  if (!arbiter_.acquire(stop_request_.get_token()))
    return false;
  bin_cleanup::run_if_due(); // [BinCleanup.md#run_if_due]
  if (!stop_requested() && !arbiter_.yield_requested())
    start_due(workers);
  return true;
}

bool Synchronize::in_rounds(unsigned workers) const
{
  return sync_type_ == SyncType::Continuous &&
         (workers > 1 || !under_way_.empty());
}

void Synchronize::wait_for_round() // [Synchronize.md#round-wait]
{
  std::unique_lock<std::mutex> lock(cv_mutex_);
  cv_.wait_for(lock, stop_request_.get_token(), std::chrono::seconds(1),
               [this] { return ended_runs_.load() != seen_ended_runs_; });
  seen_ended_runs_ = ended_runs_.load();
}

void Synchronize::end_rounds() // [Synchronize.md#rounds-end]
{
  {
    std::unique_lock<std::mutex> lock(pass_mutex_);
    item_done_.wait(lock, [this] { return running_.empty(); });
  }
  collect_ended();
}

void Synchronize::collect(ItemOutcome &outcome) // [Synchronize.md#item-outcome]
{
  plan_.append(outcome.plan);
  std::ranges::move(outcome.unreachable, std::back_inserter(unreachable_));
  const std::lock_guard<std::mutex> lock(notes_mutex_);
  std::ranges::move(outcome.notes, std::back_inserter(notes_));
}

void Synchronize::pass() // [Synchronize.md#parallel-pass]
{
  sync_items();
  if (!touches_nothing())
    bin_cleanup::run_if_due(); // [BinCleanup.md#run_if_due]
  if (role_ == SyncRole::Background)
    arbiter_.release();
}

void Synchronize::sync_items()
{
  [[maybe_unused]] SshSessionScope
      ssh_sessions; // [Synchronize.md#ssh-sessions]
  const unsigned workers =
      parallel_sync::worker_count(Config::instance().settings());
  parallel_ = workers > 1;
  std::vector<ItemRun> runs = runs_of_this_pass();
  if (parallel_)
    run_on_workers(runs, workers);
  else
    run_in_turn(runs);
  for (ItemRun &run : runs)
    collect(run.outcome);
}

void Synchronize::report_unreachable(ItemRun &run)
{
  const SyncItem &i = run.item;
  if (!std::exchange(run.memory->reachable, false))
    return;
  const fsu::FileInfoResult why = check_path_.refusal(
      i.source(), i.target()); // [Synchronize.md#unreachable-reason]
  const bool told = why != fsu::FileInfoResult::OK &&
                    why != fsu::FileInfoResult::UnknownError;
  const bool needs_the_user =
      why == fsu::FileInfoResult::AuthenticationFailed ||
      why == fsu::FileInfoResult::AccessTokenExpired ||
      why == fsu::FileInfoResult::ServerNotTrusted;
  const wstring message =
      translation::translate("source_or_target_not_reachable") + i.source() +
      L" -> " + i.target() +
      (told ? L" (" + fsu::make_error_message(why) + L")" : wstring());
  if (i.warn_if_unreachable() ||
      needs_the_user) { // [Synchronize.md#unreachable_]
    log_warning(message);
    report_sync_error(message);
  } else
    log_info(message);
  run.outcome.unreachable.push_back(
      {i.name(), message, i.warn_if_unreachable() || needs_the_user});
}

void Synchronize::note(LogLevel level,
                       const wstring &text) // [Synchronize.md#notes]
{
  const LogMessage message{level, util::wstring_to_string(text)};
  if (ItemRun *run = CurrentRun::get())
    return run->outcome.notes.push_back(message);
  if (Synchronize *inst = this_.load()) {
    const std::lock_guard<std::mutex> lock(inst->notes_mutex_);
    inst->notes_.push_back(message);
  }
}

LastRun Synchronize::last_run_of(const ItemRun &run,
                                 const SyncReport &report) const
{
  return {run.memory->reachable, report.errors().size(),
          report.errors().empty() ? wstring() : report.errors().front(),
          run.memory->known_files};
}

namespace {
enum class StateKind { None, PassOnly, Kept }; // [Synchronize.md#sync-state]

StateKind state_kind(const SyncItem &item, SyncType type)
{
  if (type == SyncType::CountFiles)
    return StateKind::None;
  if (item.two_way_sync() || item.track_moves())
    return StateKind::Kept;
  return item.delete_in_target()
             ? StateKind::PassOnly
             : StateKind::None; // [Synchronize.md#pass-only-state]
}

class SyncStateKeeper { // [Synchronize.md#sync-state]
  const SyncItem &item_;
  const bool persist_;
  std::optional<SyncState> state_;
  fs::path file() const
  {
    return sync_state_file_path(sync_state_dir(), item_.name());
  }

public:
  SyncStateKeeper(const SyncItem &item, StateKind kind, bool persist)
      : item_(item), persist_(persist && kind == StateKind::Kept)
  {
    if (kind == StateKind::Kept)
      state_ = read_sync_state(file(), item.source(), item.target());
    if (kind != StateKind::None && !state_)
      state_.emplace(item.source(), item.target());
    if (state_)
      state_->pass_only(kind == StateKind::PassOnly);
  }
  ~SyncStateKeeper()
  {
    if (state_ && persist_ && state_->changed())
      write_sync_state(file(), *state_);
  }
  SyncStateKeeper(const SyncStateKeeper &) = delete;
  SyncStateKeeper &operator=(const SyncStateKeeper &) = delete;
  SyncState *state() { return state_ ? &*state_ : nullptr; }
  bool knows_files() const
  {
    return state_ && !state_->pass_only() && !state_->empty();
  }
  void start_over()
  {
    state_.emplace(item_.source(), item_.target());
  } // [Synchronize.md#vanished-target]
  void complete() // [Synchronize.md#complete-pass]
  {
    if (state_)
      state_->forget_unseen();
  }
};
} // namespace

namespace {
bool names_a_directory(const SyncItem &i) // [Synchronize.md#vanished-target]
{
  return i.sync_item_type() != SyncItemType::File ||
         fs::path(i.target()).filename() != fs::path(i.source()).filename();
}
} // namespace

bool Synchronize::target_vanished(
    const SyncItem &i) const // [Synchronize.md#vanished-target]
{
  if (i.ssh_target())
    return i.sync_item_type() != SyncItemType::File &&
           !ssh_is_directory(i.target());
  const fs::path target = without_volume_spec(i.target());
  std::error_code ec;
  return !fs::exists(names_a_directory(i) ? target : target.parent_path(), ec);
}

void Synchronize::report_sync_item(ItemRun &run)
{
  const SyncItem &i = run.item;
  SyncReport report;
  {
    SyncReportGuard guard(&report);
    run_sync_item(run);
  }
  const std::size_t files = run.outcome.files;
  for (const wstring &line : report.hint_lines()) { // [CopyLog.md#hints]
    log_warning(line);
    note(LogLevel::Warning, line);
  }
  const LastRun last_run = last_run_of(run, report);
  Config::instance().record_last_run(
      i.name(), last_run); // [Synchronize.md#record_last_run]
  if (!stop_requested())   // [Synchronize.md#status-of-a-whole-pass]
    item_status::record(i, last_run);
  if (!i.backup_proof() ||
      Config::instance().settings().backup_proof_path().empty() ||
      (files == 0 && report.empty()))
    return;
  write_copy_log(Config::instance().settings().backup_proof_path(), i, files,
                 report);
}

namespace {
bool read_only(const wstring &path,
               bool ssh) // [Synchronize.md#write-protected]
{
  return ssh ? ssh_read_only_filesystem(path)
             : fsu::read_only_filesystem(without_volume_spec(
                   path)); // [SyncFileSsh.md#ssh_read_only_filesystem]
}

} // namespace

void Synchronize::report_protected(const char *message_id, const wstring &path)
    const // [Synchronize.md#write-protected]
{
  const wstring message = translation::translate(message_id) + path;
  if (sync_type_ ==
      SyncType::Preview) // [Synchronize.md#preview-of-a-protected-item]
    return note(LogLevel::Error, message);
  log_error(message);
  report_sync_error(message);
}

bool Synchronize::write_protected(
    const SyncItem &i) const // [Synchronize.md#write-protected]
{
  const bool source_written =
      i.two_way_sync() ||
      (i.del_aftercopy() &&
       !i.ssh_source()); // an SSH source is never deleted for a move
  const bool source = source_written && read_only(i.source(), i.ssh_source());
  if (read_only(i.target(), i.ssh_target()))
    report_protected("target_read_only", i.target());
  else if (source && i.two_way_sync())
    report_protected("source_read_only", i.source());
  else {
    if (source) // [Synchronize.md#move-from-a-protected-source]
      report_protected("source_read_only_not_moved", i.source());
    return false;
  }
  return true;
}

void Synchronize::run_sync_item(ItemRun &run)
{
  const SyncItem &i = run.item;
  try {
    if (!check_path_(i.source(), i.target(),
                     i.ssh_path_type() != SSHPATH::none)) {
      report_unreachable(run);
      return;
    }
    run.memory->reachable = true;
    if (const std::optional<wstring> refused = target_encryption::refusal(
            i)) { // [Synchronize.md#encryption-refused]
      log_error(*refused, i.name());
      report_sync_error(*refused + L" " + i.name());
      return;
    }
    if (sync_type_ == SyncType::CountFiles || !write_protected(i)) {
      run_reachable_item(run);
      prune_generations(run);
    }
  } catch (std::filesystem::filesystem_error const &ex) {
    fsu::handle_last_error(ex);
    report_sync_error(string_to_wstring(ex.what()));
    return;
  } catch (const std::exception &ex) {
    log_error(translation::translate("sync_item_failed"), i.name());
    log_error(string_to_wstring(ex.what()));
    report_sync_error(string_to_wstring(ex.what()));
    return;
  } catch (...) {
    log_error(translation::translate("sync_item_unknown_error"), i.name());
    report_sync_error(translation::translate("unknown_error"));
    return;
  }
  if (!touches_nothing())
    Config::instance().refresh_last_sync(
        i.name()); // [Synchronize.md#snapshot-vs-config]
}

void Synchronize::prune_generations(
    ItemRun &run) // [Synchronize.md#prune_generations]
{
  const SyncItem &i = run.item;
  if (touches_nothing() || !i.father_son_principle() ||
      i.max_generations() == 0 || stop_requested())
    return;
  const auto now = std::chrono::steady_clock::now();
  const std::optional<GenerationsPruned> &last = run.memory->pruned;
  if (last && last->limit == i.max_generations() &&
      now - last->at < GENERATIONS_PRUNE_INTERVAL)
    return;
  run.memory->pruned = {i.max_generations(), now};
  const std::size_t count =
      generations::prune_target(i, stop_request_.get_token());
  if (count > 0)
    log_info(translation::translate("generations_pruned",
                                    {std::to_wstring(count), i.name()}));
}

void Synchronize::run_reachable_item(ItemRun &run)
{
  const SyncItem &i = run.item;
  std::size_t &files = run.outcome.files;
  SyncStateKeeper keeper(i, state_kind(i, sync_type_),
                         !touches_nothing()); // [Synchronize.md#sync-state]
  if (i.two_way_sync() && keeper.knows_files() &&
      target_vanished(i)) { // [Synchronize.md#vanished-target]
    const wstring message =
        translation::translate("target_dir_vanished", {i.name(), i.target()});
    log_warning(message);
    note(LogLevel::Warning, message);
    keeper.start_over();
  }
  if (keeper.state() != nullptr &&
      mass_deletion_approved_) // [Synchronize.md#mass-deletion-approved]
    keeper.state()->approve_mass_deletion();
  if (i.sync_item_type() == SyncItemType::Dir) {
    SyncDir sd(i, files, touches_nothing(), keeper.state());
    sd();
  } else if (i.sync_item_type() == SyncItemType::File) {
    std::error_code ec;
    const bool is_target_dir =
        i.ssh_target() ? is_ssh_target_dir(i.target(), *run.memory)
                       : fs::is_directory(without_volume_spec(i.target()), ec);
    SyncFile(i, files, touches_nothing(), is_target_dir, keeper.state())();
  } else if (i.sync_item_type() == SyncItemType::Tree) {
    SyncTree sync(i, files, touches_nothing(), keeper.state());
    sync();
  }
  if (!stopping() && !stop_requested())
    keeper.complete();
  if (keeper.state() != nullptr && !keeper.state()->pass_only())
    run.memory->known_files = keeper.state()->files().size();
}

void Synchronize::pass_aborted(
    const wstring &reason) // [Synchronize.md#pass-aborted]
{
  const wstring message = translation::translate("sync_aborted") + reason;
  log_fatal(message);
  note(LogLevel::Error, message);
}

void Synchronize::operator()()
{
  log_debug(L"Synchronize::operator()()");
  this_.store(this);
  const StopScope scope(
      stop_request_.get_token()); // [Synchronize.md#StopScope]
  try {
    if (sync_type_ == SyncType::Continuous)
      watch_items(); // [Synchronize.md#watcher_]
    do {
#ifdef _TEST
      ++loop_iterations_;
#endif
      const unsigned workers =
          parallel_sync::worker_count(Config::instance().settings());
      if (in_rounds(workers)) { // [Synchronize.md#continuous-rounds]
        if (!round(workers))
          break;
      } else {
        if (!arbiter_.acquire(stop_request_.get_token()))
          break;
        pass();
      }
      if (sync_type_ == SyncType::Continuous && !stop_requested())
        wait_for_round();
    } while (sync_type_ == SyncType::Continuous && !stop_requested());
  } catch (const std::exception &ex) {
    pass_aborted(string_to_wstring(ex.what()));
  } catch (...) {
    pass_aborted(translation::translate("unknown_error"));
  }
  end_rounds(); // [Synchronize.md#rounds-end]
  arbiter_.release();

#ifdef _WXWIDGETS
  if (sync_controler_ != nullptr && !sync_controler_->sync_finished()) {
    sync_controler_->count_files(count_files_);
    sync_controler_->plan(std::move(plan_)); // [Synchronize.md#preview]
    sync_controler_->unreachable(
        std::move(unreachable_));              // [Synchronize.md#unreachable_]
    sync_controler_->notes(std::move(notes_)); // [Synchronize.md#notes]
    sync_controler_->set_sync_finished();
  }
#endif
  finished_ = true; // [Synchronize.md#finished]
  log_debug(L"End of Synchronize::operator()()");
}

} // namespace AFS_Core

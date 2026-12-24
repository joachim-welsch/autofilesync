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
#include <tuple>
#include "AfsCommon.h"
#include "FileUtil.h"
#include "ScopedConfig.h"
#include "ScopedLog.h"
#include "TestPaths.h"
#include <algorithm>
#include <atomic>
#include <stop_token>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
import afs_core.config;
import afs_core.device;
import afs_core.parallel_sync;
import afs_core.settings;
import afs_core.ssh_host_key_verification;
import afs_core.sync_arbiter;
import afs_core.sync_item;
import afs_core.sync_plan;
import afs_core.sync_progress;
import afs_core.synchronize;
import utilities.cpu_topology;
import utilities.system_info;
import utilities.translation;

using namespace AFS_Core;

namespace {

namespace fs = std::filesystem;
using std::wstring;
using std::chrono::milliseconds;
constexpr milliseconds PATIENCE{5000}; // [ParallelSyncTests.md#patience]

class Meeting { // [ParallelSyncTests.md#Meeting]
  std::mutex mutex_;
  std::condition_variable changed_;
  int present_ = 0;

public:
  bool arrive_and_wait_for(int expected)
  {
    std::unique_lock lock(mutex_);
    ++present_;
    changed_.notify_all();
    return changed_.wait_for(lock, PATIENCE,
                             [&] { return present_ >= expected; });
  }
  bool wait_for(int expected)
  {
    std::unique_lock lock(mutex_);
    return changed_.wait_for(lock, PATIENCE,
                             [&] { return present_ >= expected; });
  }
};

class Starts { // [ParallelSyncTests.md#Starts]
  mutable std::mutex mutex_;
  mutable std::condition_variable changed_;
  std::map<wstring, int> count_;
  bool open_ = false;

public:
  Starts() = default;
  Starts(const Starts &) = delete;
  Starts &operator=(const Starts &) = delete;
  ~Starts() // [ParallelSyncTests.md#Starts]
  {
    release();
    if (Synchronize::has_instance())
      Synchronize::destroy();
  }
  void add(const wstring &name)
  {
    const std::lock_guard lock(mutex_);
    ++count_[name];
    changed_.notify_all();
  }
  int of(const wstring &name) const
  {
    const std::lock_guard lock(mutex_);
    const auto found = count_.find(name);
    return found == count_.end() ? 0 : found->second;
  }
  bool reach(const wstring &name, int count) const
  {
    std::unique_lock lock(mutex_);
    return changed_.wait_for(lock, PATIENCE, [&] {
      const auto found = count_.find(name);
      return found != count_.end() && found->second >= count;
    });
  }
  void hold_until_released()
  {
    std::unique_lock lock(mutex_);
    changed_.wait_for(lock, 2 * PATIENCE, [&] { return open_; });
  }
  void release()
  {
    const std::lock_guard lock(mutex_);
    open_ = true;
    changed_.notify_all();
  }
};

class StartOrder {
  mutable std::mutex mutex_;
  std::vector<wstring> names_;

public:
  void add(const wstring &name)
  {
    const std::lock_guard lock(mutex_);
    names_.push_back(name);
  }
  std::vector<wstring> names() const
  {
    const std::lock_guard lock(mutex_);
    return names_;
  }
};

class ParallelSyncTests
    : public ::testing::Test { // [ParallelSyncTests.md#left-as-found]
protected:
  const fs::path root_ =
      fs::temp_directory_path() / ("autofilesync_parallel_test_" +
                                   std::to_string(system_info::current_pid()));
  const tu::ScopedConfig config_;

  void SetUp() override
  {
    fs::remove_all(root_);
    fs::create_directories(root_);
  }
  void TearDown() override
  {
    if (Synchronize::has_instance())
      Synchronize::destroy();
    Synchronize::on_item_start({});
    std::error_code ec;
    fs::permissions(root_ / "blocked", fs::perms::owner_all, ec);
    fs::remove_all(root_, ec);
  }
  SyncItem dir_item(const wstring &name, const fs::path &source,
                    const fs::path &target) const
  {
    fs::create_directories(root_ / source);
    std::ofstream(root_ / source / "brief.txt") << "Inhalt von " << source;
    return SyncItem(name, SyncItemType::Dir, (root_ / source).wstring(),
                    (root_ / target).wstring(), L"");
  }
  void add_independent_items(int count) const
  {
    for (int number = 1; number <= count; ++number) {
      const std::string id = std::to_string(number);
      Config::instance().add(dir_item(L"item" + std::to_wstring(number),
                                      "source" + id, "target" + id));
    }
  }
  void add_cyclic_item(const wstring &name, const fs::path &source,
                       const fs::path &target) const
  {
    SyncItem item = dir_item(name, source, target);
    item.sync_cycle(0);
    Config::instance().add(item);
  }
  static void run_in_parallel(uint16_t workers)
  {
    Config::instance().settings().parallel_sync(true);
    Config::instance().settings().worker_threads(workers);
  }
  static bool finishes(const Synchronize &sync)
  {
    const auto give_up = std::chrono::steady_clock::now() + 2 * PATIENCE;
    while (!sync.finished() && std::chrono::steady_clock::now() < give_up)
      std::this_thread::sleep_for(milliseconds(10));
    return sync.finished();
  }
  fs::path log_file() const { return root_ / "parallel.log"; }
  std::vector<std::string> log_lines() const
  {
    std::ifstream file(log_file());
    std::vector<std::string> lines;
    for (std::string line; std::getline(file, line);)
      lines.push_back(line);
    return lines;
  }
  bool copied(int number) const
  {
    return fs::exists(root_ / ("target" + std::to_string(number)) /
                      "brief.txt");
  }
};

SshAccount account(const std::string &name, const std::string &host)
{
  SshAccount retval;
  retval.set_name(name);
  retval.set_user("anna");
  retval.set_host(host);
  return retval;
}

SyncItem tree_item(const wstring &name, const wstring &source,
                   const wstring &target)
{
  return SyncItem(name, SyncItemType::Tree, source, target, L"");
}

SyncItem local_item(const fs::path &source, const fs::path &target)
{
  const fs::path base = fs::temp_directory_path() / "autofilesync_rule";
  return tree_item(L"item", (base / source).wstring(),
                   (base / target).wstring());
}
} // namespace

TEST(
    ParallelSyncRuleTests,
    TheAutomaticNumberOfWorkersFollowsTheCores) // [ParallelSyncTests.md#workers]
{
  const unsigned cores = cpu_topology::physical_cores();

  EXPECT_EQ(parallel_sync::automatic_workers(),
            std::clamp(cores, parallel_sync::MIN_WORKERS,
                       parallel_sync::MAX_AUTOMATIC_WORKERS));
  EXPECT_GE(parallel_sync::max_workers(), parallel_sync::MIN_WORKERS);
  EXPECT_LE(parallel_sync::max_workers(), parallel_sync::MAX_WORKERS);
  EXPECT_GE(parallel_sync::max_workers(), parallel_sync::automatic_workers());
}

TEST(ParallelSyncRuleTests,
     SwitchedOffMeansOneWorker) // [ParallelSyncTests.md#workers]
{
  Settings settings;
  settings.worker_threads(6);

  EXPECT_FALSE(settings.parallel_sync()) << "off unless the user asks for it";
  EXPECT_EQ(parallel_sync::worker_count(settings), 1u);
}

TEST(
    ParallelSyncRuleTests,
    TheChosenNumberOfWorkersIsKeptWithinTheLimits) // [ParallelSyncTests.md#workers]
{
  Settings settings;
  settings.parallel_sync(true);

  EXPECT_EQ(settings.worker_threads(), 0u) << "automatic unless chosen";
  EXPECT_EQ(parallel_sync::worker_count(settings),
            parallel_sync::automatic_workers());
  settings.worker_threads(1);
  EXPECT_EQ(parallel_sync::worker_count(settings), parallel_sync::MIN_WORKERS);
  settings.worker_threads(2);
  EXPECT_EQ(parallel_sync::worker_count(settings), 2u);
  settings.worker_threads(60000);
  EXPECT_EQ(parallel_sync::worker_count(settings),
            parallel_sync::max_workers());
}

TEST(
    ParallelSyncRuleTests,
    TheSettingsSurviveWritingAndReading) // [ParallelSyncTests.md#left-as-found]
{
  const fs::path file =
      fs::path(TestPaths::scratch_dir()) / "parallel_sync_test.json";
  const tu::ScopedConfig config;
  Config::instance().settings().parallel_sync(true);
  Config::instance().settings().worker_threads(3);
  ASSERT_TRUE(Config::instance().write(file.wstring()));

  Config::instance().reset();
  EXPECT_FALSE(Config::instance().settings().parallel_sync());
  EXPECT_EQ(Config::instance().settings().worker_threads(), 0u);
  ASSERT_TRUE(Config::instance().read(file.wstring()));

  EXPECT_TRUE(Config::instance().settings().parallel_sync());
  EXPECT_EQ(Config::instance().settings().worker_threads(), 3u);
  std::error_code ec;
  fs::remove(file, ec);
}

TEST(ParallelSyncRuleTests, ItemsWithNothingInCommonRunTogether)
{
  EXPECT_TRUE(parallel_sync::may_run_together(local_item("a/src", "a/dst"),
                                              local_item("b/src", "b/dst")));
  EXPECT_TRUE(parallel_sync::may_run_together(local_item("fotos", "sicher"),
                                              local_item("fotos2", "sicher2")))
      << "a name that only begins like another one is another directory";
}

TEST(ParallelSyncRuleTests,
     ItemsThatShareAPlaceDoNotRunTogether) // [ParallelSyncTests.md#overlap]
{
  const SyncItem item = local_item("a/src", "a/dst");

  EXPECT_FALSE(parallel_sync::may_run_together(item, item));
  EXPECT_FALSE(
      parallel_sync::may_run_together(item, local_item("b/src", "a/dst")))
      << "same target";
  EXPECT_FALSE(
      parallel_sync::may_run_together(item, local_item("a/src", "b/dst")))
      << "same source";
  EXPECT_FALSE(
      parallel_sync::may_run_together(item, local_item("a/dst", "c/dst")))
      << "the target of one is the source of the other";
  EXPECT_FALSE(
      parallel_sync::may_run_together(item, local_item("b/src", "a/dst/tief")))
      << "a target below the other target";
  EXPECT_FALSE(parallel_sync::may_run_together(item, local_item("a", "b/dst")))
      << "a source above the other source";
  EXPECT_FALSE(parallel_sync::may_run_together(
      item, local_item("b/src", fs::path("a") / "x" / ".." / "dst")))
      << "the same directory written another way";
}

TEST(
    ParallelSyncRuleTests,
    AnItemThatFollowsLinksRunsWithNoOtherLocalItem) // [ParallelSyncTests.md#links]
{
  SyncItem follower = local_item("a/src", "a/dst");
  follower.symlink_mode(SymlinkMode::Follow);

  EXPECT_FALSE(
      parallel_sync::may_run_together(follower, local_item("b/src", "b/dst")));
  EXPECT_FALSE(
      parallel_sync::may_run_together(local_item("b/src", "b/dst"), follower));
}

TEST(ParallelSyncRuleTests,
     PlacesOnAServerAreComparedPerAccount) // [ParallelSyncTests.md#accounts]
{
  const tu::ScopedConfig config;
  Config::instance().add(account("nas", "nas.example"), true);
  Config::instance().add(account("buero", "buero.example"), true);
  const wstring local = (fs::temp_directory_path() / "rule_src").wstring();
  const SyncItem on_nas = tree_item(L"a", local + L"1", L"nas:/backup/fotos");

  EXPECT_FALSE(parallel_sync::may_run_together(
      on_nas, tree_item(L"b", local + L"2", L"nas:/backup/fotos/2026")));
  EXPECT_TRUE(parallel_sync::may_run_together(
      on_nas, tree_item(L"b", local + L"2", L"nas:/backup/musik")));
  EXPECT_TRUE(parallel_sync::may_run_together(
      on_nas, tree_item(L"b", local + L"2", L"buero:/backup/fotos")))
      << "the same path on another server is another place";
}

TEST(ParallelSyncRuleTests,
     AnAccountServesTwoItemsAtATime) // [ParallelSyncTests.md#accounts]
{
  const tu::ScopedConfig config;
  Config::instance().add(account("nas", "nas.example"), true);
  Config::instance().add(account("buero", "buero.example"), true);
  const wstring local = (fs::temp_directory_path() / "rule_src").wstring();
  const std::vector<SyncItem> running{
      tree_item(L"a", local + L"1", L"nas:/backup/a"),
      tree_item(L"b", local + L"2", L"nas:/backup/b")};

  EXPECT_FALSE(parallel_sync::admits(
      running, tree_item(L"c", local + L"3", L"nas:/backup/c")));
  EXPECT_TRUE(parallel_sync::admits(
      running, tree_item(L"c", local + L"3", L"buero:/backup/c")));
  EXPECT_TRUE(parallel_sync::admits(
      {running.front()}, tree_item(L"c", local + L"3", L"nas:/backup/c")));
  EXPECT_FALSE(parallel_sync::admits(
      {running.front()}, tree_item(L"c", local + L"3", L"nas:/backup/a")))
      << "the places still must not touch";
}

TEST(ParallelSyncRuleTests,
     APhoneServesOneItemAtATime) // [ParallelSyncTests.md#accounts]
{
  const tu::ScopedConfig config;
  const std::string phone(32, 'a');
  Config::instance().add(
      Device{phone, "Handy", std::string(64, 'b'), "ssh-ed25519 AAAA"});
  Config::instance().add(account(phone, "192.0.2.7"), true);
  const wstring local = (fs::temp_directory_path() / "rule_src").wstring();
  const wstring remote = wstring(phone.begin(), phone.end()) + L":/";

  EXPECT_FALSE(
      parallel_sync::admits({tree_item(L"a", local + L"1", remote + L"DCIM")},
                            tree_item(L"b", local + L"2", remote + L"Music")));
}

TEST_F(
    ParallelSyncTests,
    IndependentItemsRunAtTheSameTime) // [ParallelSyncTests.md#IndependentItemsRunAtTheSameTime]
{
  add_independent_items(2);
  run_in_parallel(2);
  Meeting meeting;
  std::atomic<int> met{0};
  Synchronize::on_item_start(
      [&](const wstring &) { met += meeting.arrive_and_wait_for(2) ? 1 : 0; });

  Synchronize *sync = Synchronize::create(SyncType::Single);

  ASSERT_TRUE(finishes(*sync));
  EXPECT_EQ(met.load(), 2);
  EXPECT_EQ(sync->most_running_items(), 2);
  EXPECT_TRUE(copied(1));
  EXPECT_TRUE(copied(2));
}

TEST_F(
    ParallelSyncTests,
    SwitchedOffItemsRunInTheOrderOfTheConfiguration) // [ParallelSyncTests.md#switched-off]
{
  add_independent_items(4);
  Config::instance().settings().worker_threads(4);
  StartOrder order;
  Synchronize::on_item_start([&](const wstring &name) {
    order.add(name);
    std::this_thread::sleep_for(milliseconds(20));
  });

  Synchronize *sync = Synchronize::create(SyncType::Single);

  ASSERT_TRUE(finishes(*sync));
  EXPECT_EQ(sync->most_running_items(), 1);
  EXPECT_EQ(order.names(),
            (std::vector<wstring>{L"item1", L"item2", L"item3", L"item4"}));
  for (int number = 1; number <= 4; ++number)
    EXPECT_TRUE(copied(number)) << number;
}

TEST_F(ParallelSyncTests,
       NoMoreItemsRunThanThereAreWorkers) // [ParallelSyncTests.md#width]
{
  add_independent_items(6);
  run_in_parallel(2);
  Synchronize::on_item_start(
      [](const wstring &) { std::this_thread::sleep_for(milliseconds(50)); });

  Synchronize *sync = Synchronize::create(SyncType::Single);

  ASSERT_TRUE(finishes(*sync));
  EXPECT_EQ(sync->most_running_items(), 2);
  for (int number = 1; number <= 6; ++number)
    EXPECT_TRUE(copied(number)) << number;
}

TEST_F(
    ParallelSyncTests,
    ItemsThatShareAPlaceRunOneAfterTheOther) // [ParallelSyncTests.md#ItemsThatShareAPlaceRunOneAfterTheOther]
{
  Config::instance().add(dir_item(L"first", "eingang", "sammlung"));
  Config::instance().add(dir_item(L"second", "sammlung", "sicherung"));
  run_in_parallel(4);
  StartOrder order;
  Synchronize::on_item_start([&](const wstring &name) {
    order.add(name);
    std::this_thread::sleep_for(milliseconds(100));
  });

  Synchronize *sync = Synchronize::create(SyncType::Single);

  ASSERT_TRUE(finishes(*sync));
  EXPECT_EQ(sync->most_running_items(), 1);
  EXPECT_EQ(order.names(), (std::vector<wstring>{L"first", L"second"}));
  EXPECT_TRUE(fs::exists(root_ / "sicherung" / "brief.txt"));
}

TEST_F(
    ParallelSyncTests,
    AnItemThatWaitsDoesNotHoldBackTheItemsBehindIt) // [ParallelSyncTests.md#overtaking]
{
  Config::instance().add(dir_item(L"first", "eingang", "sammlung"));
  Config::instance().add(dir_item(L"waits", "sammlung", "sicherung"));
  Config::instance().add(dir_item(L"free", "musik", "musik_sicher"));
  run_in_parallel(4);
  Meeting meeting;
  std::atomic<int> met{0};
  Synchronize::on_item_start([&](const wstring &name) {
    if (name != L"waits")
      met += meeting.arrive_and_wait_for(2) ? 1 : 0;
  });

  Synchronize *sync = Synchronize::create(SyncType::Single);

  ASSERT_TRUE(finishes(*sync));
  EXPECT_EQ(met.load(), 2) << "first and free met while waits was held back";
  EXPECT_EQ(sync->most_running_items(), 2);
  EXPECT_TRUE(fs::exists(root_ / "sicherung" / "brief.txt"));
}

TEST_F(
    ParallelSyncTests,
    AFailingItemLeavesTheOthersAlone) // [ParallelSyncTests.md#AFailingItemLeavesTheOthersAlone]
{
  fs::create_directories(root_ / "blocked" / "child");
  fs::permissions(root_ / "blocked", fs::perms::none);
  Config::instance().add(SyncItem(L"bad", SyncItemType::Dir,
                                  (root_ / "blocked" / "child").wstring(),
                                  (root_ / "bad_target").wstring(), L""));
  add_independent_items(2);
  run_in_parallel(3);

  Synchronize *sync = Synchronize::create(SyncType::Single);

  ASSERT_TRUE(finishes(*sync));
  EXPECT_TRUE(copied(1));
  EXPECT_TRUE(copied(2));
}

TEST_F(
    ParallelSyncTests,
    StopEndsEveryRunningItem) // [ParallelSyncTests.md#StopEndsEveryRunningItem]
{
  add_independent_items(3);
  run_in_parallel(2);
  Meeting started;
  Synchronize::on_item_start([&](const wstring &) {
    started.arrive_and_wait_for(2);
    const auto give_up = std::chrono::steady_clock::now() + PATIENCE;
    while (!Synchronize::stopping() &&
           std::chrono::steady_clock::now() < give_up)
      std::this_thread::sleep_for(milliseconds(5));
  });
  Synchronize *sync = Synchronize::create(SyncType::Single);
  ASSERT_TRUE(started.wait_for(2));

  Synchronize::stop();

  ASSERT_TRUE(finishes(*sync));
  EXPECT_EQ(sync->started_items(), 2)
      << "nothing is started after the stop request";
  EXPECT_FALSE(copied(3));
}

TEST_F(
    ParallelSyncTests,
    ThePreviewListsTheItemsInTheOrderOfTheConfiguration) // [ParallelSyncTests.md#preview]
{
  add_independent_items(3);
  run_in_parallel(3);
  Synchronize::on_item_start([](const wstring &name) {
    if (name == L"item1")
      std::this_thread::sleep_for(milliseconds(150));
  });

  Synchronize *sync = Synchronize::create(SyncType::Preview);

  ASSERT_TRUE(finishes(*sync));
  std::vector<wstring> items;
  for (const PlannedStep &step : sync->plan().steps())
    items.push_back(step.item);
  EXPECT_EQ(items, (std::vector<wstring>{L"item1", L"item2", L"item3"}));
  EXPECT_FALSE(copied(1)) << "a preview copies nothing";
}

TEST_F(ParallelSyncTests,
       TheFilesOfAllItemsAreCounted) // [ParallelSyncTests.md#counting]
{
  add_independent_items(5);
  std::ofstream(root_ / "source3" / "zweite.txt") << "noch eine";
  run_in_parallel(4);

  Synchronize *sync = Synchronize::create(SyncType::CountFiles);

  ASSERT_TRUE(finishes(*sync));
  EXPECT_EQ(sync->counted_files(), 6u);
  EXPECT_FALSE(copied(1)) << "counting copies nothing";
}

TEST_F(
    ParallelSyncTests,
    TheContinuousSynchronisationCopiesWhatChangesLater) // [ParallelSyncTests.md#continuous]
{
  for (int number = 1; number <= 3; ++number) {
    const std::string id = std::to_string(number);
    SyncItem item = dir_item(L"item" + std::to_wstring(number), "source" + id,
                             "target" + id);
    item.sync_cycle(0);
    Config::instance().add(item);
  }
  run_in_parallel(3);
  Synchronize *sync = Synchronize::create(SyncType::Continuous);
  const auto appears = [&](const fs::path &file) {
    const auto give_up = std::chrono::steady_clock::now() + PATIENCE;
    while (!fs::exists(file) && std::chrono::steady_clock::now() < give_up)
      std::this_thread::sleep_for(milliseconds(20));
    return fs::exists(file);
  };
  ASSERT_TRUE(appears(root_ / "target3" / "brief.txt"));

  std::ofstream(root_ / "source2" / "nachtrag.txt") << "später";

  EXPECT_TRUE(appears(root_ / "target2" / "nachtrag.txt"));
  EXPECT_FALSE(sync->finished());
}

TEST_F(ParallelSyncTests,
       EveryRunningItemShowsItsProgress) // [ParallelSyncTests.md#progress]
{
  add_independent_items(2);
  run_in_parallel(2);
  Meeting meeting;
  std::mutex mutex;
  std::set<wstring> shown;
  Synchronize::on_item_start([&](const wstring &) {
    if (!meeting.arrive_and_wait_for(2))
      return;
    const ProgressSnapshot snapshot = Synchronize::instance().progress();
    const std::lock_guard lock(mutex);
    for (const ActiveFile &active : snapshot.active)
      shown.insert(active.item);
  });

  Synchronize *sync = Synchronize::create(SyncType::Single);

  ASSERT_TRUE(finishes(*sync));
  EXPECT_EQ(shown, (std::set<wstring>{L"item1", L"item2"}));
  EXPECT_TRUE(sync->progress().active.empty());
  EXPECT_EQ(sync->progress().files_done, 2u);
}

TEST_F(ParallelSyncTests,
       OneItemAtATimeUsesTheFirstLane) // [ParallelSyncTests.md#progress]
{
  add_independent_items(3);
  std::mutex mutex;
  std::vector<ProgressSnapshot> seen;
  Synchronize::on_item_start([&](const wstring &) {
    const std::lock_guard lock(mutex);
    seen.push_back(Synchronize::instance().progress());
  });

  Synchronize *sync = Synchronize::create(SyncType::Single);

  ASSERT_TRUE(finishes(*sync));
  ASSERT_EQ(seen.size(), 3u);
  for (std::size_t item = 0; item < seen.size(); ++item) {
    ASSERT_EQ(seen[item].active.size(), 1u);
    EXPECT_EQ(seen[item].active[0].lane, 0u);
    EXPECT_EQ(seen[item].active[0].item, L"item" + std::to_wstring(item + 1));
    EXPECT_EQ(seen[item].files_done, item);
  }
}

TEST_F(ParallelSyncTests,
       EveryLogLineOfAnItemNamesIt) // [ParallelSyncTests.md#log-context]
{
  add_independent_items(2);
  run_in_parallel(2);
  const tu::ScopedLog log(log_file(), LogLevel::Info);

  Synchronize *sync = Synchronize::create(SyncType::Single);

  ASSERT_TRUE(finishes(*sync));
  for (const std::string id : {"1", "2"}) {
    std::size_t named = 0;
    for (const std::string &line : log_lines())
      if (line.find("source" + id) != std::string::npos ||
          line.find("target" + id) != std::string::npos) {
        EXPECT_NE(line.find("\t[item" + id + "] "), std::string::npos) << line;
        ++named;
      }
    EXPECT_GT(named, 0u) << "item" << id << " logged nothing about its folder";
  }
}

TEST_F(ParallelSyncTests,
       OneItemAtATimeLogsAsBefore) // [ParallelSyncTests.md#log-context]
{
  add_independent_items(2);
  const tu::ScopedLog log(log_file(), LogLevel::Info);

  Synchronize *sync = Synchronize::create(SyncType::Single);

  ASSERT_TRUE(finishes(*sync));
  const std::vector<std::string> lines = log_lines();
  EXPECT_FALSE(lines.empty());
  for (const std::string &line : lines)
    EXPECT_EQ(line.find("\t[item"), std::string::npos) << line;
}

class HostKeyQuestionsTests
    : public ::testing::Test { // [ParallelSyncTests.md#host-key-questions]
protected:
  HostKeyQuestions questions_;
  std::atomic<int> asked_{0};
  std::atomic<int> open_{0};
  std::atomic<int> most_open_{0};

  bool answer_slowly(bool answer)
  {
    ++asked_;
    most_open_ = std::max(most_open_.load(), ++open_);
    std::this_thread::sleep_for(milliseconds(30));
    --open_;
    return answer;
  }
  bool waiter_arrives() const
  {
    const auto give_up = std::chrono::steady_clock::now() + PATIENCE;
    while (questions_.waiting() == 0 &&
           std::chrono::steady_clock::now() < give_up)
      std::this_thread::sleep_for(milliseconds(1));
    return questions_.waiting() > 0;
  }
};

TEST_F(HostKeyQuestionsTests, OnlyOneQuestionIsOpenAtATime)
{
  std::atomic<int> accepted{0};
  std::vector<std::thread> workers;
  for (int host = 0; host < 4; ++host)
    workers.emplace_back([&, host] {
      if (questions_.ask("server" + std::to_string(host), "SHA256:abc",
                         [&](const std::string &, const std::string &) {
                           return answer_slowly(true);
                         }))
        ++accepted;
    });
  for (std::thread &worker : workers)
    worker.join();

  EXPECT_EQ(asked_, 4);
  EXPECT_EQ(most_open_, 1);
  EXPECT_EQ(accepted, 4);
}

TEST_F(HostKeyQuestionsTests, WhoWaitsForTheSameKeyTakesTheAnswerOver)
{
  for (const bool answer : {true, false}) {
    asked_ = 0;
    bool waiter_came = false;
    bool second_answer = !answer;
    std::thread second;
    const bool first_answer = questions_.ask(
        "server", "SHA256:abc",
        [&](const std::string &host, const std::string &fingerprint) {
          ++asked_;
          second = std::thread([&, host, fingerprint] {
            second_answer =
                questions_.ask(host, fingerprint,
                               [&](const std::string &, const std::string &) {
                                 ++asked_;
                                 return !answer;
                               });
          });
          waiter_came = waiter_arrives();
          return answer;
        });
    second.join();

    EXPECT_TRUE(waiter_came);
    EXPECT_EQ(asked_, 1) << "the second thread asked for itself";
    EXPECT_EQ(first_answer, answer);
    EXPECT_EQ(second_answer, answer);
    EXPECT_EQ(questions_.waiting(), 0u);
  }
}

TEST_F(HostKeyQuestionsTests, AnotherKeyOfTheSameHostIsAskedForItself)
{
  bool second_answer = true;
  std::thread second;
  const bool first_answer = questions_.ask(
      "server", "SHA256:abc",
      [&](const std::string &host, const std::string &) {
        ++asked_;
        second = std::thread([&, host] {
          second_answer =
              questions_.ask(host, "SHA256:other",
                             [&](const std::string &, const std::string &) {
                               return answer_slowly(false);
                             });
        });
        EXPECT_TRUE(waiter_arrives());
        EXPECT_EQ(open_, 0) << "the second question did not wait";
        return true;
      });
  second.join();

  EXPECT_EQ(asked_, 2);
  EXPECT_TRUE(first_answer);
  EXPECT_FALSE(second_answer);
}

TEST_F(
    HostKeyQuestionsTests,
    AQuestionThatFailsCountsAsRefusedAndFreesTheLine) // [ParallelSyncTests.md#host-key-questions]
{
  bool second_answer = true;
  std::thread second;
  EXPECT_THROW(
      std::ignore = questions_.ask(
          "server", "SHA256:abc",
          [&](const std::string &host, const std::string &fingerprint) -> bool {
            second = std::thread([&, host, fingerprint] {
              second_answer = questions_.ask(host, fingerprint, {});
            });
            EXPECT_TRUE(waiter_arrives());
            throw std::runtime_error("no window");
          }),
      std::runtime_error);
  second.join();

  EXPECT_FALSE(second_answer);
  EXPECT_TRUE(questions_.ask(
      "server", "SHA256:abc",
      [](const std::string &, const std::string &) { return true; }));
  EXPECT_FALSE(questions_.ask("server", "SHA256:abc", {}))
      << "without anybody to ask nothing is accepted";
}

TEST_F(
    ParallelSyncTests,
    AnItemThatThrowsOnAWorkerIsNotedAndTheOtherItemsStillRun) // [ParallelSyncTests.md#item-throws]
{
  add_independent_items(3);
  run_in_parallel(2);
  Synchronize::on_item_start([](const wstring &name) {
    if (name == L"item2")
      throw std::runtime_error("item two broke");
  });

  Synchronize *sync = Synchronize::create(SyncType::Single);

  ASSERT_TRUE(finishes(*sync)) << "an item that never reports back holds the "
                                  "pass for ever";
  EXPECT_TRUE(copied(1));
  EXPECT_FALSE(copied(2));
  EXPECT_TRUE(copied(3));
  const std::string expected =
      translation::translate_utf8("sync_aborted") + "item two broke";
  EXPECT_EQ(std::ranges::count_if(sync->notes(),
                                  [&](const LogMessage &note) {
                                    return note.level == LogLevel::Error &&
                                           note.text.find(expected) !=
                                               std::string::npos;
                                  }),
            1);
}

TEST_F(
    ParallelSyncTests,
    AnItemThatThrowsInTurnEndsThePassWithANote) // [ParallelSyncTests.md#item-throws]
{
  add_independent_items(2);
  Synchronize::on_item_start([](const wstring &name) {
    if (name == L"item1")
      throw std::runtime_error("item one broke");
  });

  Synchronize *sync = Synchronize::create(SyncType::Single);

  ASSERT_TRUE(finishes(*sync));
  EXPECT_FALSE(copied(1));
  const std::string expected =
      translation::translate_utf8("sync_aborted") + "item one broke";
  EXPECT_TRUE(std::ranges::any_of(sync->notes(), [&](const LogMessage &note) {
    return note.level == LogLevel::Error &&
           note.text.find(expected) != std::string::npos;
  }));
}

TEST_F(
    ParallelSyncTests,
    ALongItemDoesNotHoldUpTheOthersInContinuousMode) // [ParallelSyncTests.md#stage-two]
{
  add_cyclic_item(L"long", "archiv", "archiv_sicher");
  add_cyclic_item(L"short", "notizen", "notizen_sicher");
  run_in_parallel(2);
  Starts starts;
  Synchronize::on_item_start([&](const wstring &name) {
    starts.add(name);
    if (name == L"long")
      starts.hold_until_released();
  });

  Synchronize::create(SyncType::Continuous);

  ASSERT_TRUE(starts.reach(L"long", 1));
  EXPECT_TRUE(starts.reach(L"short", 3))
      << "short was not run again while long was under way";
  EXPECT_EQ(starts.of(L"long"), 1) << "an item must not run beside itself";
  std::ofstream(root_ / "notizen" / "nachtrag.txt") << "später";
  const int seen = starts.of(L"short");
  EXPECT_TRUE(starts.reach(L"short", seen + 2));
  EXPECT_TRUE(fs::exists(root_ / "notizen_sicher" / "nachtrag.txt"));
  starts.release();
  EXPECT_TRUE(starts.reach(L"long", 2)) << "long is run again once it is done";
}

TEST_F(
    ParallelSyncTests,
    AnItemWaitsForTheOneItSharesAPlaceWithAcrossTheTicks) // [ParallelSyncTests.md#stage-two]
{
  add_cyclic_item(L"first", "eingang", "sammlung");
  add_cyclic_item(L"waits", "sammlung", "sicherung");
  add_cyclic_item(L"free", "musik", "musik_sicher");
  run_in_parallel(3);
  Starts starts;
  Synchronize::on_item_start([&](const wstring &name) {
    starts.add(name);
    if (name == L"first")
      starts.hold_until_released();
  });

  Synchronize::create(SyncType::Continuous);

  ASSERT_TRUE(starts.reach(L"first", 1));
  ASSERT_TRUE(starts.reach(L"free", 3));
  EXPECT_EQ(starts.of(L"waits"), 0)
      << "waits ran although first, which writes its source, was under way";
  starts.release();
  EXPECT_TRUE(starts.reach(L"waits", 1));
}

TEST_F(ParallelSyncTests,
       ItemsThatShareAPlaceTakeTurns) // [ParallelSyncTests.md#taking-turns]
{
  add_cyclic_item(L"first", "eingang", "sammlung");
  add_cyclic_item(L"second", "sammlung", "sicherung");
  run_in_parallel(2);
  Starts starts;
  Synchronize::on_item_start([&](const wstring &name) {
    starts.add(name);
    std::this_thread::sleep_for(milliseconds(20));
  });

  Synchronize *sync = Synchronize::create(SyncType::Continuous);

  EXPECT_TRUE(starts.reach(L"second", 3))
      << "first, which is always due, kept second out";
  EXPECT_TRUE(starts.reach(L"first", 3));
  EXPECT_EQ(sync->most_running_items(), 1);
}

TEST_F(ParallelSyncTests,
       AStopWaitsForTheItemsUnderWay) // [ParallelSyncTests.md#stage-two-stop]
{
  add_cyclic_item(L"long", "archiv", "archiv_sicher");
  add_cyclic_item(L"short", "notizen", "notizen_sicher");
  run_in_parallel(2);
  Starts starts;
  Synchronize::on_item_start([&](const wstring &name) {
    starts.add(name);
    if (name == L"long")
      starts.hold_until_released();
  });
  Synchronize *sync = Synchronize::create(SyncType::Continuous);
  ASSERT_TRUE(starts.reach(L"long", 1));
  ASSERT_TRUE(starts.reach(L"short", 2));

  Synchronize::stop();
  std::this_thread::sleep_for(milliseconds(300));

  EXPECT_FALSE(sync->finished()) << "finished although long was under way";
  const int short_runs = starts.of(L"short");
  starts.release();
  EXPECT_TRUE(finishes(*sync));
  EXPECT_EQ(starts.of(L"long"), 1);
  EXPECT_LE(starts.of(L"short"), short_runs + 1)
      << "items were started after the stop";
  EXPECT_TRUE(sync->progress().active.empty());
}

TEST_F(
    ParallelSyncTests,
    TheServiceStartsNothingNewWhileTheProgramWaits) // [ParallelSyncTests.md#stage-two-yield]
{
  add_cyclic_item(L"long", "archiv", "archiv_sicher");
  add_cyclic_item(L"short", "notizen", "notizen_sicher");
  run_in_parallel(2);
  Starts starts;
  Synchronize::on_item_start([&](const wstring &name) {
    starts.add(name);
    if (name == L"long")
      starts.hold_until_released();
  });
  Synchronize::create(SyncType::Continuous, nullptr, SyncRole::Background);
  ASSERT_TRUE(starts.reach(L"long", 1));
  ASSERT_TRUE(starts.reach(L"short", 2));

  const std::stop_token abort;
  std::atomic_bool program_runs{false};
  SyncArbiter program(SyncRole::Foreground);
  std::thread waiting([&] { program_runs = program.acquire(abort); });
  std::this_thread::sleep_for(milliseconds(1500));
  const int short_runs = starts.of(L"short");
  std::this_thread::sleep_for(milliseconds(1500));

  EXPECT_EQ(starts.of(L"short"), short_runs)
      << "the service went on starting items while the program waited";
  EXPECT_FALSE(program_runs) << "the program ran beside an item of the service";
  starts.release();
  waiting.join();
  EXPECT_TRUE(program_runs);
  std::this_thread::sleep_for(milliseconds(500));
  EXPECT_EQ(starts.of(L"long"), 1) << "the service ran beside the program";
  program.release();
  EXPECT_TRUE(starts.reach(L"long", 2));
}

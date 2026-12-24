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
#include "AfsCommon.h"
#include "SshTest.h"
#include "FileUtil.h"
#include "DirUtil.h"
#include "ScopedConfig.h"
#include "SyncWait.h"
#include "TestPaths.h"
#include <atomic>
#include <thread>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <optional>
#include <stop_token>
import afs_core.synchronize;
import afs_core.sync_file_ssh;
import afs_core.config;
import utilities.str_util;
import utilities.system_info;
import utilities.logging;
import utilities.translation;

using namespace AFS_Core; // [SynchronizeTests.md#stop-flag-regression]

namespace {
class SynchronizeTests
    : public ::testing::Test { // [SynchronizeTests.md#left-as-found]
protected:
  const std::filesystem::path root_ =
      std::filesystem::temp_directory_path() /
      ("autofilesync_synchronize_test_" +
       std::to_string(system_info::current_pid()));
  const std::filesystem::path ssh_dir_ =
      std::filesystem::path(tu::test_temp_dir()) / "afx_sshcache";
  const std::wstring log_ = Logging::instance().get_log_file_path_name();
  const LogLevel log_level_ = Logging::instance().get_log_level();
  const tu::ScopedConfig config_;

  void TearDown() override
  {
    if (Synchronize::has_instance())
      Synchronize::destroy();
    Logging::instance().set_log_level(log_level_);
    Logging::instance().set_log_file_path_name(log_);
    std::error_code ec;
    std::filesystem::permissions(root_ / "blocked",
                                 std::filesystem::perms::owner_all, ec);
    std::filesystem::remove_all(root_, ec);
    std::filesystem::remove_all(ssh_dir_, ec);
  }
};
} // namespace

TEST_F(SynchronizeTests, ContinuousSyncKeepsRunningPastFirstPass)
{
  Synchronize *sync = Synchronize::create(SyncType::Continuous);
  ASSERT_TRUE(sync != nullptr);
  std::this_thread::sleep_for(std::chrono::milliseconds(
      1300)); // [SynchronizeTests.md#second-pass-timing]

  EXPECT_GE(sync->loop_iterations(), 2);

  Synchronize::destroy(); // stops and joins the worker thread
}

TEST_F(
    SynchronizeTests,
    OneItemFilesystemErrorDoesNotStopOtherItems) // [SynchronizeTests.md#OneItemFilesystemErrorDoesNotStopOtherItems]
{
  namespace fs = std::filesystem;
  const fs::path test_dir = root_;
  fs::remove_all(test_dir);
  fs::create_directories(test_dir / "blocked" / "child");
  fs::create_directories(test_dir / "goodSource");
  fs::create_directories(test_dir / "goodTarget");
  fs::permissions(test_dir / "blocked", fs::perms::none);

  Config::instance().reset();
  Config::instance().add(SyncItem(L"bad", SyncItemType::Dir,
                                  (test_dir / "blocked" / "child").wstring(),
                                  (test_dir / "badTarget").wstring(), L""));
  Config::instance().add(SyncItem(L"good", SyncItemType::Dir,
                                  (test_dir / "goodSource").wstring(),
                                  (test_dir / "goodTarget").wstring(), L""));

  Synchronize *sync = Synchronize::create(SyncType::Single);
  ASSERT_TRUE(sync != nullptr);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));

  EXPECT_NE(Config::instance().syncitems()[1].last_sync(),
            (std::chrono::steady_clock::time_point::
                 min)()); // [SynchronizeTests.md#second-item-reached]

  Synchronize::destroy();
  fs::permissions(test_dir / "blocked", fs::perms::owner_all);
  fs::remove_all(test_dir);
  Config::instance().reset();
}

TEST_F(SynchronizeTests, CheckDestruction)
{
  Synchronize *sync = Synchronize::create(SyncType::Single);
  EXPECT_TRUE(sync != nullptr);
  Synchronize::destroy();
  EXPECT_FALSE(Synchronize::has_instance());
}

TEST_F(SynchronizeTests, CheckPathExists)
{
  EXPECT_FALSE(Synchronize::create(SyncType::Single)
                   ->path_exists(TestPaths::scratch_dir() + L"/notexisting"));
  Synchronize::destroy();
}

TEST_F(
    SynchronizeTests,
    SshTargetDirCheckIsCachedAcrossPasses) // [SynchronizeTests.md#SshTargetDirCheckIsCachedAcrossPasses]
{
  SKIP_WITHOUT_SSH_SERVER(); // [SynchronizeTests.md#needs-reachable-server]
  Config::instance().reset();
  SshAccount acc;
  acc.set_name("localhost");
  acc.set_user(SSHTest::SSH_USER);
  acc.set_host(SSHTest::SSH_HOST);
  acc.set_password(SSHTest::SSH_PASSWORD);
  Config::instance().add(acc, true);

  const std::string dir =
      ssh_dir_.string(); // [SynchronizeTests.md#preconditions-for-check]
  std::filesystem::create_directories(dir);
  const std::string src_file = tu::concat_path(dir, "quelle.txt");
  std::ofstream(src_file) << "Inhalt";

  SyncItem si(L"sshitem", SyncItemType::File,
              util::string_to_wstring(
                  src_file), // [SynchronizeTests.md#account-before-syncitem]
              L"localhost:" + util::string_to_wstring(dir), L"*");
  si.sync_cycle(0);
  Config::instance().add(si, true);

  ssh_is_directory_call_count = 0;
  Synchronize *sync = Synchronize::create(SyncType::Continuous);
  ASSERT_TRUE(sync != nullptr);
  for (int i = 0; i < 80 && sync->loop_iterations() < 3; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  EXPECT_GE(sync->loop_iterations(), 3);
  Synchronize::destroy();

  EXPECT_EQ(
      ssh_is_directory_call_count.load(),
      1); // every pass runs the check, but only the first may actually connect
  Config::instance().reset();
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}

namespace {
int count_lines_containing(const std::filesystem::path &file,
                           const std::string &text)
{
  std::ifstream in(file);
  int count = 0;
  for (std::string line; std::getline(in, line);)
    if (line.find(text) != std::string::npos)
      ++count;
  return count;
}
} // namespace

TEST_F(
    SynchronizeTests,
    NewerTargetIsLoggedExactlyOnceAcrossPasses) // [SynchronizeTests.md#NewerTargetIsLoggedExactlyOnceAcrossPasses]
{
  namespace fs = std::filesystem;
  using namespace std::chrono;
  const fs::path test_dir = root_;
  fs::remove_all(test_dir);
  fs::create_directories(test_dir / "source");
  fs::create_directories(test_dir / "target");
  const fs::path source = test_dir / "source" / "vokabeln.txt";
  const fs::path target = test_dir / "target" / "vokabeln.txt";
  std::ofstream(source) << "alter Stand";
  std::ofstream(target) << "neuer Stand";
  fs::last_write_time(source, fs::last_write_time(target) - hours(1));
  const std::wstring previous_log =
      Logging::instance().get_log_file_path_name();
  const LogLevel previous_level = Logging::instance().get_log_level();
  const fs::path log = test_dir / "sync.log";
  Logging::instance().set_log_file_path_name(log.wstring());
  Logging::instance().set_log_level(LogLevel::Info);

  Config::instance().reset();
  SyncItem si(L"newer target", SyncItemType::File, source.wstring(),
              target.wstring(), L"*");
  si.sync_cycle(0);
  CompareItems by_time;
  by_time.content(false);
  by_time.size(false);
  by_time.time(true);
  si.compare_items(by_time);
  Config::instance().add(si, true);

  Synchronize *sync = Synchronize::create(SyncType::Continuous);
  ASSERT_TRUE(sync != nullptr);
  for (int i = 0; i < 80 && sync->loop_iterations() < 4; ++i)
    std::this_thread::sleep_for(milliseconds(100));
  const int passes = sync->loop_iterations();
  Synchronize::destroy();

  EXPECT_GE(passes, 3)
      << "the message must have had several passes to repeat itself";
  EXPECT_EQ(count_lines_containing(
                log, util::wstring_to_string(
                         translation::translate("target_newer_not_copied"))),
            1);
  EXPECT_EQ(count_lines_containing(log, target.string()), 1)
      << "no other message may name the untouched target";
  std::string content;
  std::getline(std::ifstream(target), content);
  EXPECT_EQ(content, "neuer Stand");

  Logging::instance().set_log_level(previous_level);
  Logging::instance().set_log_file_path_name(previous_log);
  Config::instance().reset();
  std::error_code ec;
  fs::remove_all(test_dir, ec);
}

TEST_F(
    SynchronizeTests,
    ContentConflictIsLoggedExactlyOnceAcrossPasses) // [SynchronizeTests.md#ContentConflictIsLoggedExactlyOnceAcrossPasses]
{
  namespace fs = std::filesystem;
  using namespace std::chrono;
  const fs::path test_dir = root_;
  fs::remove_all(test_dir);
  fs::create_directories(test_dir / "source");
  fs::create_directories(test_dir / "target");
  const fs::path source = test_dir / "source" / "vokabeln.txt";
  const fs::path target = test_dir / "target" / "vokabeln.txt";
  std::ofstream(source) << "Stand A";
  std::ofstream(target) << "Stand B";
  fs::last_write_time(source, fs::last_write_time(target));
  const std::wstring previous_log =
      Logging::instance().get_log_file_path_name();
  const LogLevel previous_level = Logging::instance().get_log_level();
  const fs::path log = test_dir / "sync.log";
  Logging::instance().set_log_file_path_name(log.wstring());
  Logging::instance().set_log_level(LogLevel::Info);

  Config::instance().reset();
  SyncItem si(L"content conflict", SyncItemType::File, source.wstring(),
              target.wstring(), L"*");
  si.sync_cycle(0);
  si.two_way_sync(true);
  si.conflict_copies(
      false); // the test is about the report, not the resolution (TwoWaySyncTests.md#conflict-copies)
  CompareItems all;
  all.content(true);
  all.size(true);
  all.time(true);
  si.compare_items(all);
  Config::instance().add(si, true);

  Synchronize *sync = Synchronize::create(SyncType::Continuous);
  ASSERT_TRUE(sync != nullptr);
  for (int i = 0; i < 80 && sync->loop_iterations() < 4; ++i)
    std::this_thread::sleep_for(milliseconds(100));
  const int passes = sync->loop_iterations();
  Synchronize::destroy();

  EXPECT_GE(passes, 3)
      << "the message must have had several passes to repeat itself";
  const std::string message = util::wstring_to_string(
      translation::translate("content_conflict_not_copied"));
  EXPECT_EQ(count_lines_containing(log, " Error\t" + message), 1);
  EXPECT_EQ(count_lines_containing(log, target.string()), 1)
      << "no other message may name the untouched target";
  std::string source_content, target_content;
  std::getline(std::ifstream(source) >> std::ws, source_content);
  std::getline(std::ifstream(target) >> std::ws, target_content);
  EXPECT_EQ(source_content, "Stand A");
  EXPECT_EQ(target_content, "Stand B");

  Logging::instance().set_log_level(previous_level);
  Logging::instance().set_log_file_path_name(previous_log);
  Config::instance().reset();
  std::error_code ec;
  fs::remove_all(test_dir, ec);
}

namespace { // [SynchronizeTests.md#request-stop-must-not-block]
std::optional<LastRun> last_run_after_one_pass(const std::wstring &source,
                                               const std::wstring &target)
{
  Config::instance().reset();
  Config::instance().add(
      SyncItem(L"lauf", SyncItemType::Dir, source, target, L"*"));
  Synchronize::create(SyncType::Single);
  std::this_thread::sleep_for(std::chrono::milliseconds(400));
  Synchronize::destroy();
  const std::optional<LastRun> run =
      Config::instance().syncitems().at(0).last_run();
  Config::instance().reset();
  return run;
}
} // namespace

TEST_F(
    SynchronizeTests,
    LastRunIsRecordedInTheConfiguration) // [SynchronizeTests.md#LastRunIsRecordedInTheConfiguration]
{
  const std::filesystem::path root = root_;
  std::filesystem::create_directories(root / "quelle");
  std::filesystem::create_directories(root / "ziel");
  std::ofstream(root / "quelle" / "a.txt") << "a";

  const std::optional<LastRun> run = last_run_after_one_pass(
      (root / "quelle").wstring(), (root / "ziel").wstring());

  std::filesystem::remove_all(root);
  ASSERT_TRUE(run.has_value()) << "Der Durchlauf hat nichts eingetragen.";
  EXPECT_TRUE(run->reachable);
  EXPECT_EQ(run->errors, 0u);
}

TEST_F(SynchronizeTests, UnreachableSourceIsRecordedAsSuch)
{
  const std::filesystem::path root = root_;
  std::filesystem::create_directories(root / "ziel");

  const std::optional<LastRun> run = last_run_after_one_pass(
      (root / "gibt-es-nicht").wstring(), (root / "ziel").wstring());

  std::filesystem::remove_all(root);
  ASSERT_TRUE(run.has_value()) << "Der Durchlauf hat nichts eingetragen.";
  EXPECT_FALSE(run->reachable);
}

TEST(SyncControlerTests, RequestStopReturnsImmediatelyUnlikeStopSync)
{
  const tu::ScopedConfig config;
  auto &sc = SyncControler::instance();
  sc.reset_state();
  ASSERT_TRUE(sc.start_sync(SyncType::Continuous));

  const auto start = std::chrono::steady_clock::now();
  sc.request_stop();
  const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::steady_clock::now() - start)
                              .count();
  EXPECT_LT(elapsed_ms, 200) << "request_stop() must signal and return, not "
                                "wait for the worker to finish";

  sc.destroy_synchronize(); // [SynchronizeTests.md#cleanup-via-destroy]
  sc.reset_state();
  Config::instance().reset();
}

namespace {

class ReportingControler
    : public SyncControler { // [SynchronizeTests.md#ReportingControler]
public:
  using SyncControler::set_sync_finished;
};

class SyncControlerTest
    : public ::testing::Test { // [SynchronizeTests.md#SyncControlerTest]
protected:
  const tu::ScopedConfig config_;
  const std::filesystem::path root_ =
      std::filesystem::temp_directory_path() /
      ("afs_controler_" + std::to_string(system_info::current_pid()));
  ReportingControler controler_;

  void SetUp() override
  {
    std::filesystem::remove_all(root_);
    std::filesystem::create_directories(root_ / "ziel");
    tu::write_text_file(root_ / "quelle" / "a.txt", "a");
    tu::write_text_file(root_ / "quelle" / "b.txt", "b");
    SyncItem si(L"lauf", SyncItemType::Dir, (root_ / "quelle").wstring(),
                (root_ / "ziel").wstring(), L"*");
    si.sync_cycle(0);
    Config::instance().add(si);
  }

  void TearDown() override
  {
    controler_.destroy_synchronize();
    std::error_code ec;
    std::filesystem::remove_all(root_, ec);
  }
};

} // namespace

TEST_F(
    SyncControlerTest,
    APassForOneDeviceLeavesTheOtherItemsAlone) // [SynchronizeTests.md#device-filter]
{
  const Device phone{std::string(32, 'a'), "Pixel", std::string(64, 'e'),
                     "ssh-ed25519 AAAA"};
  Config::instance().add(phone);
  const auto pass = [](const std::string &device) {
    Synchronize *sync = Synchronize::create(
        SyncType::Single, nullptr, SyncRole::Foreground, false, device);
    const bool ended = tu::wait_finished(sync);
    Synchronize::destroy();
    return ended;
  };

  ASSERT_TRUE(pass(phone.id));
  EXPECT_TRUE(std::filesystem::is_empty(root_ / "ziel"))
      << "an item that has nothing to do with the phone was synchronised";
  EXPECT_THROW(Synchronize::instance(), std::runtime_error);
  EXPECT_NO_THROW(Synchronize::wake());

  ASSERT_TRUE(pass({}));
  EXPECT_TRUE(std::filesystem::exists(root_ / "ziel" / "a.txt"));
  Config::instance().remove_device(phone.id);
}

TEST_F(
    SyncControlerTest,
    StopSyncEndsTheRunAndReturnsWhenItsEndIsReported) // [SynchronizeTests.md#stop-sync-waits-for-the-end]
{
  ASSERT_TRUE(controler_.start_sync(SyncType::Continuous));
  std::atomic<bool> returned{false};
  std::jthread stopper([&] {
    controler_.stop_sync();
    returned = true;
  });

  EXPECT_TRUE(tu::wait_finished(&Synchronize::instance()))
      << "a continuous run ends only when it is asked to";
  EXPECT_FALSE(returned) << "the end was not reported yet";
  EXPECT_FALSE(controler_.sync_finished());
  controler_.set_sync_finished();
  stopper.join();

  EXPECT_TRUE(returned);
  EXPECT_TRUE(controler_.sync_finished());
}

TEST_F(
    SyncControlerTest,
    StopSyncReturnsAtOnceWhenNoRunIsUnderWay) // [SynchronizeTests.md#stop-sync-without-a-run]
{
  controler_.stop_sync();
  EXPECT_FALSE(controler_.sync_finished()) << "nothing ran, nothing ended";
  ASSERT_TRUE(controler_.start_sync(SyncType::Single));
  ASSERT_TRUE(tu::wait_finished(&Synchronize::instance()));
  controler_.set_sync_finished();

  controler_.stop_sync();

  EXPECT_TRUE(controler_.sync_finished());
  EXPECT_TRUE(std::filesystem::exists(root_ / "ziel" / "b.txt"))
      << "a stop after the end takes nothing back";
}

TEST_F(SyncControlerTest,
       ProgressIsThatOfTheRun) // [SynchronizeTests.md#controler-progress]
{
  EXPECT_EQ(controler_.progress().files_done, 0u);
  EXPECT_TRUE(controler_.progress().active.empty());
  ASSERT_TRUE(controler_.start_sync(SyncType::Single));
  ASSERT_TRUE(tu::wait_finished(&Synchronize::instance()));

  const ProgressSnapshot progress = controler_.progress();

  EXPECT_EQ(progress.files_done, 2u);
  EXPECT_TRUE(progress.active.empty());
}

namespace {

class SyncScheduleTest
    : public ::testing::Test { // [SynchronizeTests.md#SyncScheduleTest]
protected:
  const std::filesystem::path root_ =
      std::filesystem::temp_directory_path() /
      ("afs_schedule_" + std::to_string(system_info::current_pid()));
  const std::filesystem::path source_ = root_ / "quelle";
  const std::filesystem::path target_ = root_ / "ziel";

  void SetUp() override
  {
    std::filesystem::remove_all(root_);
    std::filesystem::create_directories(target_);
    tu::write_text_file(source_ / "a.txt", "a");
    Config::instance().reset();
  }

  void TearDown() override
  {
    if (Synchronize::has_instance())
      Synchronize::destroy();
    Config::instance().reset();
    std::error_code ec;
    std::filesystem::remove_all(root_, ec);
  }

  void add_item(uint16_t cycle_seconds, bool enabled = true) const
  {
    SyncItem si(L"lauf", SyncItemType::Dir, source_.wstring(),
                target_.wstring(), L"*");
    si.sync_cycle(cycle_seconds);
    si.enabled(enabled);
    Config::instance().add(si);
  }

  static Synchronize *pass(SyncType type) // [SynchronizeTests.md#pass]
  {
    Synchronize *sync = Synchronize::create(type);
    if (type == SyncType::Continuous)
      std::this_thread::sleep_for(std::chrono::milliseconds(400));
    else
      tu::wait_finished(sync); // [SyncWait.md#wait_finished]
    return sync;
  }

  bool in_target(const char *name) const
  {
    return std::filesystem::exists(target_ / name);
  }
};

} // namespace

TEST_F(
    SyncScheduleTest,
    DisabledItemIsSkippedByARun) // [SynchronizeTests.md#DisabledItemIsSkippedByARun]
{
  add_item(0, false);

  pass(SyncType::Single);

  EXPECT_FALSE(in_target("a.txt"))
      << "ein deaktiviertes Item darf nichts kopieren";
  const SyncItem item = Config::instance().syncitems().at(0);
  EXPECT_EQ(item.last_sync(), (std::chrono::steady_clock::time_point::min)())
      << "ein uebersprungenes Item bekommt keinen Zeitstempel";
  EXPECT_FALSE(item.last_run().has_value())
      << "ein uebersprungenes Item bekommt keinen letzten Lauf";
}

TEST_F(SyncScheduleTest, DisabledItemIsSkippedByThePreviewToo)
{
  add_item(0, false);

  Synchronize *sync = pass(SyncType::Preview);

  EXPECT_TRUE(sync->plan().empty());
  EXPECT_FALSE(in_target("a.txt"));
}

TEST_F(
    SyncScheduleTest,
    ItemWaitsForItsCycleBeforeItRunsAgain) // [SynchronizeTests.md#cycle-timing]
{
  add_item(30);
  Synchronize *sync = pass(SyncType::Continuous);
  ASSERT_TRUE(in_target("a.txt")) << "der erste Durchlauf laeuft sofort";
  tu::write_text_file(source_ / "b.txt", "b");

  std::this_thread::sleep_for(std::chrono::milliseconds(2500));

  EXPECT_GE(sync->loop_iterations(), 2)
      << "der Takt muss weitergelaufen sein, sonst sagt der Test nichts";
  EXPECT_FALSE(in_target("b.txt"))
      << "vor Ablauf der Pause darf das Item nicht erneut laufen";
}

TEST_F(
    SyncScheduleTest,
    ItemRunsAgainOnceItsCycleHasElapsed) // [SynchronizeTests.md#cycle-timing]
{
  add_item(1);
  pass(SyncType::Continuous);
  ASSERT_TRUE(in_target("a.txt"));
  tu::write_text_file(source_ / "b.txt", "b");

  std::this_thread::sleep_for(std::chrono::milliseconds(2500));

  EXPECT_TRUE(in_target("b.txt"))
      << "nach Ablauf der Pause muss das Item erneut laufen";
}

TEST_F(
    SyncScheduleTest,
    ASingleRunHonoursThePauseOfTheLastRun) // [SynchronizeTests.md#cycle-timing]
{
  add_item(30);
  pass(SyncType::Single);
  Synchronize::destroy();
  ASSERT_TRUE(in_target("a.txt"));
  tu::write_text_file(source_ / "b.txt", "b");

  pass(SyncType::Single);

  EXPECT_FALSE(in_target("b.txt"))
      << "auch ein einzelner Lauf wartet die Pause seit dem letzten Lauf ab";
}

TEST_F(SyncScheduleTest,
       PreviewIgnoresThePause) // [SynchronizeTests.md#PreviewIgnoresThePause]
{
  add_item(30);
  pass(SyncType::Single);
  Synchronize::destroy();
  ASSERT_TRUE(in_target("a.txt"));
  tu::write_text_file(source_ / "b.txt", "b");

  Synchronize *sync = pass(SyncType::Preview);

  const SyncPlan &plan = sync->plan();
  ASSERT_EQ(plan.steps().size(), 1u)
      << "die Vorschau muss das Item trotz laufender Pause ansehen";
  EXPECT_EQ(std::filesystem::path(plan.steps().front().source).filename(),
            "b.txt");
  EXPECT_FALSE(in_target("b.txt")) << "die Vorschau kopiert nichts";
}

namespace {
struct WatchedRun { // [SynchronizeTests.md#watched-run]
  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() / "autofilesync_watched_run";
  const std::filesystem::path source = dir / "source";
  const std::filesystem::path target = dir / "target";
  explicit WatchedRun(bool watch)
  {
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(source);
    std::filesystem::create_directories(target);
    std::ofstream(source / "erste.txt") << "1";
    Config::instance().reset();
    SyncItem si(L"watched", SyncItemType::Dir, source.wstring(),
                target.wstring(), L"");
    si.sync_cycle(60);
    si.watch_changes(watch);
    Config::instance().add(si, true);
  }
  ~WatchedRun()
  {
    Synchronize::destroy();
    Config::instance().reset();
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
  }
  bool appears(const char *name, int timeout_ms) const
  {
    for (int waited = 0; waited < timeout_ms; waited += 50) {
      if (std::filesystem::exists(target / name))
        return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
  }
  static std::chrono::steady_clock::time_point last_pass()
  {
    for (const SyncItem &i : Config::instance().syncitems())
      if (i.name() == L"watched")
        return i.last_sync();
    return {};
  }
  static bool
  comes_to_rest(int quiet_ms,
                int timeout_ms) // [SynchronizeTests.md#comes_to_rest]
  {
    auto seen = last_pass();
    for (int waited = 0, quiet = 0; waited < timeout_ms;
         waited += 100, quiet += 100) {
      if (quiet >= quiet_ms)
        return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      if (last_pass() != seen) {
        seen = last_pass();
        quiet = 0;
      }
    }
    return false;
  }
};
} // namespace

TEST_F(
    SynchronizeTests,
    AWatchedItemSyncsANewFileLongBeforeItsPause) // [SynchronizeTests.md#watched-run]
{
  const WatchedRun run(true);
  Synchronize::create(SyncType::Continuous);
  ASSERT_TRUE(run.appears("erste.txt", 5000))
      << "the first pass runs at once, watched or not";

  std::ofstream(run.source / "zweite.txt") << "2";

  EXPECT_TRUE(run.appears("zweite.txt", 8000))
      << "the change must trigger a pass within the settle time, not after the "
         "60 s pause";
}

TEST_F(
    SynchronizeTests,
    AChangeDuringAPassOfAWatchedItemIsNotLost) // [SynchronizeTests.md#AChangeDuringAPassOfAWatchedItemIsNotLost]
{
  constexpr std::size_t LARGE_FILE_BYTES = 64u << 20;
  const WatchedRun run(true);
  tu::write_large_file(run.source / "gross.bin", LARGE_FILE_BYTES);
  Synchronize::create(SyncType::Continuous);
  for (int waited = 0;
       !std::filesystem::exists(run.target / "gross.bin") && waited < 5000;
       ++waited)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));

  std::ofstream(run.source / "zweite.txt") << "2";

  ASSERT_EQ(WatchedRun::last_pass(),
            (std::chrono::steady_clock::time_point::min)())
      << "the pass was over before the change came - the file must be larger";
  EXPECT_TRUE(run.appears("zweite.txt", 8000))
      << "a change during a pass must lead to one more pass, not wait for the "
         "ten-minute scan";
}

TEST_F(
    SynchronizeTests,
    AWatchedRunComesToRestAfterAChange) // [SynchronizeTests.md#comes_to_rest]
{
  const WatchedRun run(true);
  Synchronize::create(SyncType::Continuous);
  ASSERT_TRUE(run.appears("erste.txt", 5000));
  std::ofstream(run.source / "zweite.txt") << "2";
  ASSERT_TRUE(run.appears("zweite.txt", 8000));

  EXPECT_TRUE(WatchedRun::comes_to_rest(5000, 20000))
      << "the passes after a change must stop once there is nothing left to do";
}

TEST_F(SynchronizeTests,
       AnUnwatchedItemWaitsForItsPause) // [SynchronizeTests.md#watched-run]
{
  const WatchedRun run(false);
  Synchronize::create(SyncType::Continuous);
  ASSERT_TRUE(run.appears("erste.txt", 5000));

  std::ofstream(run.source / "zweite.txt") << "2";

  EXPECT_FALSE(run.appears("zweite.txt", 4000))
      << "without the option the 60 s pause applies as before";
}

namespace {
bool stopping_on_another_thread(const auto &prepare)
{
  bool stopping = false;
  std::jthread([&] {
    prepare();
    stopping = Synchronize::stopping();
  }).join();
  return stopping;
}
} // namespace

TEST(StopScopeTests,
     AThreadWithoutAScopeCountsAsStopped) // [SynchronizeTests.md#stop-scope]
{
  EXPECT_TRUE(stopping_on_another_thread([] {}));
}

TEST(StopScopeTests, AScopeAnswersFromItsToken)
{
  std::stop_source source;
  const Synchronize::StopScope scope(source.get_token());
  EXPECT_FALSE(Synchronize::stopping());

  source.request_stop();

  EXPECT_TRUE(Synchronize::stopping());
}

TEST(StopScopeTests, TheScopeOpenedLastAnswersUntilItEnds)
{
  std::stop_source outer_source;
  std::stop_source inner_source;
  inner_source.request_stop();
  const Synchronize::StopScope outer(outer_source.get_token());
  {
    const Synchronize::StopScope inner(inner_source.get_token());
    EXPECT_TRUE(Synchronize::stopping());
  }
  EXPECT_FALSE(Synchronize::stopping());
}

TEST(StopScopeTests, AScopeDoesNotReachOtherThreads)
{
  std::stop_source source;
  const Synchronize::StopScope scope(source.get_token());

  EXPECT_TRUE(stopping_on_another_thread([] {}));
}

TEST(StopScopeTests, TheCurrentTokenCarriesTheScopeToAnotherThread)
{
  std::stop_source source;
  const Synchronize::StopScope scope(source.get_token());
  const std::stop_token stop = Synchronize::current_stop();
  bool before = true;
  bool after = false;

  std::jthread([&] {
    const Synchronize::StopScope shared(stop);
    before = Synchronize::stopping();
    source.request_stop();
    after = Synchronize::stopping();
  }).join();

  EXPECT_FALSE(before);
  EXPECT_TRUE(after);
}

TEST(StopScopeTests, StartOpensAScopeThatStopEndsFromAnotherThread)
{
  Synchronize::start();
  EXPECT_FALSE(Synchronize::stopping());

  std::jthread([] { Synchronize::stop(); }).join();

  EXPECT_TRUE(Synchronize::stopping());
  Synchronize::start(); // the tests after this one find transfers allowed
}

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
#include "FileUtil.h"
#include "ScopedConfig.h"
#include "TestPaths.h"
#include <chrono>
#include <ctime>
#include <filesystem>
#include <thread>
import afs_core.config;
import afs_core.schedule;
import afs_core.synchronize;
import afs_core.transfer_limit;

using namespace AFS_Core;

namespace {

namespace fs = std::filesystem;
using std::chrono::milliseconds;
constexpr int MON = 0, TUE = 1, FRI = 4, SAT = 5, SUN = 6;

constexpr uint16_t at(int hour, int minute = 0)
{
  return static_cast<uint16_t>(hour * 60 + minute);
}

uint8_t days(std::initializer_list<int> chosen)
{
  uint8_t bits = 0;
  for (int day : chosen)
    bits |= static_cast<uint8_t>(1u << day);
  return bits;
}

Schedule excluding_now() // [ScheduleTests.md#excluding_now]
{
  const std::time_t seconds =
      std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &seconds);
#else
  localtime_r(&seconds, &local);
#endif
  const int now = local.tm_hour * 60 + local.tm_min;
  return Schedule{
      true, static_cast<uint16_t>((now + 120) % Schedule::MINUTES_PER_DAY),
      static_cast<uint16_t>((now + 180) % Schedule::MINUTES_PER_DAY),
      Schedule::EVERY_DAY};
}

class ScheduleRunTest
    : public ::testing::Test { // [ScheduleTests.md#ScheduleRunTest]
protected:
  const fs::path root_ = fs::path(TestPaths::scratch_dir()) / "schedule";
  const fs::path source_dir_ = root_ / "source";
  const fs::path target_dir_ = root_ / "target";

  void SetUp() override
  {
    fs::remove_all(root_);
    fs::create_directories(source_dir_);
    fs::create_directories(target_dir_);
    Config::instance().reset();
    tu::write_text_file(source_dir_ / "brief.txt", "inhalt",
                        std::chrono::seconds(3600));
    SyncItem si(L"nach Plan", SyncItemType::Dir, source_dir_.wstring(),
                target_dir_.wstring(), L"");
    si.sync_cycle(0);
    si.schedule(excluding_now());
    Config::instance().add(si);
  }
  void TearDown() override
  {
    Synchronize::destroy();
    Config::instance().reset();
    std::error_code ec;
    fs::remove_all(root_, ec);
  }
  void run(SyncType type, milliseconds time)
  {
    Synchronize::create(type);
    std::this_thread::sleep_for(time);
    Synchronize::destroy();
  }
};

} // namespace

TEST(
    ScheduleTests,
    ADayIsSwitchedOffAndOnWithoutTouchingTheOthers) // [ScheduleTests.md#single-days]
{
  Schedule schedule{true, at(8), at(17), Schedule::EVERY_DAY};

  schedule.on(SAT, false);
  schedule.on(SUN, false);

  EXPECT_FALSE(schedule.on(SAT));
  EXPECT_FALSE(schedule.allows(SUN, at(12)));
  EXPECT_TRUE(schedule.allows(FRI, at(12)));
  EXPECT_EQ(schedule.weekdays, days({MON, TUE, 2, 3, FRI}));
  schedule.on(SAT, true);
  schedule.on(MON, true);
  EXPECT_TRUE(schedule.allows(SAT, at(12)));
  EXPECT_EQ(schedule.weekdays, days({MON, TUE, 2, 3, FRI, SAT}));
}

TEST(ScheduleTests, AnUnlimitedScheduleAllowsEverything)
{
  const Schedule schedule;

  EXPECT_TRUE(schedule.allows(MON, 0));
  EXPECT_TRUE(schedule.allows(SUN, at(23, 59)));
  EXPECT_TRUE((Schedule{false, at(8), at(9), days({MON})}).allows(SUN, at(3)))
      << "times and days mean nothing while the schedule is off";
}

TEST(ScheduleTests,
     AWindowWithinADayIncludesItsStartAndNotItsEnd) // [ScheduleTests.md#window]
{
  const Schedule schedule{true, at(8, 30), at(17), Schedule::EVERY_DAY};

  EXPECT_FALSE(schedule.allows(MON, at(8, 29)));
  EXPECT_TRUE(schedule.allows(MON, at(8, 30)));
  EXPECT_TRUE(schedule.allows(MON, at(16, 59)));
  EXPECT_FALSE(schedule.allows(MON, at(17)));
}

TEST(
    ScheduleTests,
    AWindowAcrossMidnightBelongsToTheDayItBeginsOn) // [ScheduleTests.md#midnight]
{
  const Schedule schedule{true, at(22), at(6), days({FRI})};

  EXPECT_FALSE(schedule.allows(FRI, at(21, 59)));
  EXPECT_TRUE(schedule.allows(FRI, at(22)));
  EXPECT_TRUE(schedule.allows(SAT, at(5, 59)))
      << "the early hours of Saturday continue Friday's window";
  EXPECT_FALSE(schedule.allows(SAT, at(6)));
  EXPECT_FALSE(schedule.allows(SAT, at(22))) << "Saturday is not chosen";
  EXPECT_FALSE(schedule.allows(FRI, at(3)))
      << "the early hours of Friday would continue Thursday's";
  EXPECT_TRUE((Schedule{true, at(22), at(6), days({SUN})}).allows(MON, at(1)))
      << "from Sunday into Monday";
}

TEST(ScheduleTests, EqualTimesMeanTheWholeChosenDays)
{
  const Schedule schedule{true, at(9), at(9), days({MON, TUE})};

  EXPECT_TRUE(schedule.allows(MON, 0));
  EXPECT_TRUE(schedule.allows(TUE, at(23, 59)));
  EXPECT_FALSE(schedule.allows(SUN, at(9)));
}

TEST(
    ScheduleTests,
    AScheduleWithoutDaysOrWithTimesOutOfRangeIsMadeValid) // [ScheduleTests.md#normalized]
{
  const Schedule valid = (Schedule{true, 1500, 3000, 0}).normalized();
  SyncItem item;
  item.schedule(Schedule{true, at(1), at(2), 0x80});

  EXPECT_EQ(valid.from_minute, 60u);
  EXPECT_EQ(valid.until_minute, 120u);
  EXPECT_EQ(valid.weekdays, Schedule::EVERY_DAY)
      << "no day at all would switch the item off for good";
  EXPECT_EQ(item.schedule().weekdays, Schedule::EVERY_DAY)
      << "the item only ever holds a valid schedule";
}

TEST(ScheduleTests, TheScheduleSurvivesSavingAndLoadingAndAnOlderFileHasNone)
{
  const fs::path file =
      fs::path(TestPaths::scratch_dir()) /
      "schedule_test.json"; // [ScheduleTests.md#left-as-found]
  const tu::ScopedConfig config;
  SyncItem si(L"item", SyncItemType::Tree, L"/src", L"/dst", L"");
  const Schedule nightly{true, at(22, 15), at(5, 45), days({MON, FRI})};
  si.schedule(nightly);
  Config::instance().add(si);
  Config::instance().add(
      SyncItem(L"immer", SyncItemType::Tree, L"/a", L"/b", L""));
  Config::instance().settings().transfer_limit_kb(512);
  ASSERT_TRUE(Config::instance().write(file.wstring()));

  Config::instance().reset();
  ASSERT_TRUE(Config::instance().read(file.wstring()));

  ASSERT_EQ(Config::instance().syncitems().size(), 2u);
  EXPECT_EQ(Config::instance().syncitems()[0].schedule(), nightly);
  EXPECT_EQ(Config::instance().syncitems()[1].schedule(), Schedule());
  EXPECT_EQ(Config::instance().settings().transfer_limit_kb(), 512u);
  Config::instance().reset();
  EXPECT_EQ(Config::instance().settings().transfer_limit_kb(), 0u);
}

TEST_F(
    ScheduleRunTest,
    TheRunningSynchronisationWaitsForTheSchedule) // [ScheduleTests.md#continuous]
{
  run(SyncType::Continuous, milliseconds(1500));

  EXPECT_FALSE(fs::exists(target_dir_ / "brief.txt"))
      << "copied outside the schedule";
}

TEST_F(ScheduleRunTest,
       SynchroniseOnceIgnoresTheSchedule) // [ScheduleTests.md#single]
{
  run(SyncType::Single, milliseconds(1500));

  EXPECT_TRUE(fs::exists(target_dir_ / "brief.txt"))
      << "what the user starts by hand runs at once";
}

TEST(TransferLimitTests,
     TheTimeForBytesFollowsTheLimit) // [ScheduleTests.md#time_for]
{
  using transfer_limit::time_for;
  constexpr uint64_t LIMIT = 100 * transfer_limit::BYTES_PER_KB;

  EXPECT_EQ(time_for(5 * LIMIT, 0), milliseconds(0))
      << "no limit, no time owed";
  EXPECT_EQ(time_for(0, LIMIT), milliseconds(0));
  EXPECT_EQ(time_for(LIMIT, LIMIT), milliseconds(1000));
  EXPECT_EQ(time_for(LIMIT / 2, LIMIT), milliseconds(500));
  EXPECT_EQ(time_for(uint64_t(40) << 30, uint64_t(1) << 20),
            milliseconds(40 * 1024 * 1000))
      << "40 GiB at 1 MiB/s does not overflow";
}

TEST(TransferLimitTests,
     EveryFileIsHeldBackWhateverCameBefore) // [ScheduleTests.md#pace]
{
  const tu::ScopedConfig config; // [ScheduleTests.md#left-as-found]
  Config::instance().settings().transfer_limit_kb(100);
  Synchronize::start();
  const auto timed = [](std::initializer_list<uint64_t> kilobytes) {
    const auto start = std::chrono::steady_clock::now();
    for (uint64_t count : kilobytes)
      transfer_limit::pace(count * transfer_limit::BYTES_PER_KB);
    return std::chrono::duration_cast<milliseconds>(
        std::chrono::steady_clock::now() - start);
  };

  EXPECT_GE(timed({10, 20, 30}), milliseconds(280))
      << "30 kB in three blocks at 100 kB/s take 0.3 s";
  EXPECT_GE(timed({5}), milliseconds(40))
      << "a smaller count is a new file and is paced as well";
  EXPECT_GE(timed({20, 40}), milliseconds(330))
      << "a new file whose first block is beyond the last file's size is short "
         "of that size only";
  std::this_thread::sleep_for(milliseconds(300));
  EXPECT_GE(timed({60}), milliseconds(180))
      << "a pause earns no credit for a burst";
  Config::instance().settings().transfer_limit_kb(0);
  EXPECT_LT(timed({5000}), milliseconds(50)) << "without a limit nothing waits";
}

TEST(TransferLimitTests,
     TheLimitHoldsForAllThreadsTogether) // [ScheduleTests.md#pace-in-sum]
{
  const tu::ScopedConfig config; // [ScheduleTests.md#left-as-found]
  Config::instance().settings().transfer_limit_kb(100);
  Synchronize::start();
  std::this_thread::sleep_for(milliseconds(300));
  const auto transfer = [stop = Synchronize::current_stop()] {
    const Synchronize::StopScope scope(stop); // [ScheduleTests.md#pace-in-sum]
    for (uint64_t count : {10, 20, 30})
      transfer_limit::pace(count * transfer_limit::BYTES_PER_KB);
  };
  const auto start = std::chrono::steady_clock::now();

  std::thread first(transfer);
  std::thread second(transfer);
  first.join();
  second.join();

  EXPECT_GE(std::chrono::steady_clock::now() - start, milliseconds(560))
      << "60 kB from two threads at 100 kB/s take 0.6 s";
}

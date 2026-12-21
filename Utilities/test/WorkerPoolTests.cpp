/*
 * Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of Utilities, the general-purpose helpers of AutoFileSync.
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
#include <gtest/gtest.h>
#include <UtilitiesConfig.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
import utilities.worker_pool;

using namespace Utilities;

namespace {
using std::chrono::milliseconds;
constexpr milliseconds PATIENCE{5000}; // [WorkerPoolTests.md#patience]

class Meeting { // [WorkerPoolTests.md#Meeting]
  std::mutex mutex_;
  std::condition_variable changed_;
  int present_ = 0;

public:
  bool arrive_and_wait_for(int expected)
  {
    std::unique_lock<std::mutex> lock(mutex_);
    ++present_;
    changed_.notify_all();
    return changed_.wait_for(lock, PATIENCE,
                             [&] { return present_ >= expected; });
  }
  bool wait_for(int expected)
  {
    std::unique_lock<std::mutex> lock(mutex_);
    return changed_.wait_for(lock, PATIENCE,
                             [&] { return present_ >= expected; });
  }
};

class Gate {
  std::mutex mutex_;
  std::condition_variable changed_;
  bool open_ = false;

public:
  void open()
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    open_ = true;
    changed_.notify_all();
  }
  bool pass()
  {
    std::unique_lock<std::mutex> lock(mutex_);
    return changed_.wait_for(lock, PATIENCE, [&] { return open_; });
  }
};
} // namespace

TEST(WorkerPoolTests, APoolHasAtLeastOneWorker)
{
  EXPECT_EQ(WorkerPool(0).size(), 1u);
  EXPECT_EQ(WorkerPool(3).size(), 3u);
}

TEST(WorkerPoolTests, ANewPoolIsIdle)
{
  const WorkerPool pool(3);

  EXPECT_EQ(pool.idle(), 3u);
}

TEST(WorkerPoolTests, EveryTaskRunsExactlyOnce)
{
  constexpr int TASKS = 1000;
  std::atomic<int> runs{0};
  WorkerPool pool(4);

  for (int task = 0; task < TASKS; ++task)
    pool.submit([&runs] { ++runs; });
  pool.wait_idle();

  EXPECT_EQ(runs.load(), TASKS);
  EXPECT_EQ(pool.idle(), 4u);
}

TEST(WorkerPoolTests,
     TwoTasksRunAtTheSameTime) // [WorkerPoolTests.md#TwoTasksRunAtTheSameTime]
{
  Meeting meeting;
  std::atomic<int> met{0};
  WorkerPool pool(2);

  for (int task = 0; task < 2; ++task)
    pool.submit([&] { met += meeting.arrive_and_wait_for(2) ? 1 : 0; });
  pool.wait_idle();

  EXPECT_EQ(met.load(), 2);
}

TEST(WorkerPoolTests, NoMoreTasksRunThanThereAreWorkers)
{
  std::atomic<int> running{0};
  std::atomic<int> most{0};
  WorkerPool pool(2);

  for (int task = 0; task < 8; ++task)
    pool.submit([&] {
      const int now = ++running;
      int seen = most.load();
      while (seen < now && !most.compare_exchange_weak(seen, now))
        ;
      std::this_thread::sleep_for(milliseconds(20));
      --running;
    });
  pool.wait_idle();

  EXPECT_EQ(most.load(), 2);
}

TEST(
    WorkerPoolTests,
    AThrowingTaskDoesNotEndItsWorker) // [WorkerPoolTests.md#AThrowingTaskDoesNotEndItsWorker]
{
  std::atomic<bool> ran_after{false};
  WorkerPool pool(1);

  pool.submit([] { throw std::runtime_error("task failed"); });
  pool.submit([] { throw 42; });
  pool.submit([&ran_after] { ran_after = true; });
  pool.wait_idle();

  EXPECT_TRUE(ran_after.load());
}

TEST(
    WorkerPoolTests,
    TrySubmitTakesATaskOnlyForAnIdleWorker) // [WorkerPoolTests.md#TrySubmitTakesATaskOnlyForAnIdleWorker]
{
  Meeting started;
  Gate gate;
  std::atomic<int> helped{0};
  WorkerPool pool(1);
  pool.submit([&] {
    started.arrive_and_wait_for(1);
    gate.pass();
  });
  ASSERT_TRUE(started.wait_for(1));

  EXPECT_FALSE(pool.try_submit([&helped] { ++helped; }));
  gate.open();
  pool.wait_idle();
  EXPECT_TRUE(pool.try_submit([&helped] { ++helped; }));
  pool.wait_idle();

  EXPECT_EQ(helped.load(), 1);
}

TEST(WorkerPoolTests, TrySubmitCountsTheTasksAlreadyWaiting)
{
  Meeting started;
  Gate gate;
  WorkerPool pool(2);
  pool.submit([&] {
    started.arrive_and_wait_for(1);
    gate.pass();
  });
  ASSERT_TRUE(started.wait_for(1));

  EXPECT_TRUE(pool.try_submit([&gate] { gate.pass(); }));
  EXPECT_FALSE(pool.try_submit([] {}));

  gate.open();
  pool.wait_idle();
}

TEST(
    WorkerPoolTests,
    DestructionFinishesTheRunningTaskAndDropsTheWaitingOnes) // [WorkerPoolTests.md#destruction]
{
  Meeting started;
  std::atomic<bool> finished{false};
  std::atomic<bool> waiting_ran{false};
  {
    WorkerPool pool(1);
    pool.submit([&] {
      started.arrive_and_wait_for(1);
      std::this_thread::sleep_for(milliseconds(100));
      finished = true;
    });
    pool.submit([&waiting_ran] { waiting_ran = true; });
    ASSERT_TRUE(started.wait_for(1));
  }

  EXPECT_TRUE(finished.load());
  EXPECT_FALSE(waiting_ran.load());
}

TEST(WorkerPoolTests,
     ATaskMayOwnWhatCannotBeCopied) // [WorkerPoolTests.md#move-only]
{
  std::atomic<int> value{0};
  WorkerPool pool(1);
  auto owned = std::make_unique<int>(7);

  pool.submit([&value, owned = std::move(owned)] { value = *owned; });
  pool.wait_idle();

  EXPECT_EQ(value.load(), 7);
}

TEST(WorkerPoolTests, WaitIdleReturnsAtOnceWhenNothingWasSubmitted)
{
  WorkerPool pool(2);

  pool.wait_idle();

  EXPECT_EQ(pool.idle(), 2u);
}

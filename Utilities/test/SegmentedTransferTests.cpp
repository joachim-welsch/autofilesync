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
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>
import utilities.segmented_transfer;
import utilities.worker_pool;

using namespace Utilities;

namespace {
using std::chrono::milliseconds;
constexpr uint64_t KIB = 1024;

SegmentPolicy
eager(uint64_t segment_size = KIB) // [SegmentedTransferTests.md#eager]
{
  SegmentPolicy policy;
  policy.segment_size = segment_size;
  policy.min_size = 2 * segment_size;
  policy.min_remaining = std::chrono::seconds(0);
  return policy;
}

class Record { // [SegmentedTransferTests.md#Record]
  mutable std::mutex mutex_;
  std::multiset<uint64_t> offsets_;
  std::set<std::thread::id> threads_;

public:
  void add(const Segment &segment)
  {
    const std::lock_guard lock(mutex_);
    offsets_.insert(segment.offset);
    threads_.insert(std::this_thread::get_id());
  }
  std::multiset<uint64_t> offsets() const
  {
    const std::lock_guard lock(mutex_);
    return offsets_;
  }
  std::size_t threads() const
  {
    const std::lock_guard lock(mutex_);
    return threads_.size();
  }
};

constexpr uint64_t STEPS = 8; // [SegmentedTransferTests.md#steps]

SegmentedTransfer::Stream slow_stream(Record &record, milliseconds time)
{
  return [&record, time](const Segment &segment,
                         const SegmentedTransfer::Progress &progress) {
    for (uint64_t step = 0; step < STEPS; ++step) {
      std::this_thread::sleep_for(
          std::chrono::duration_cast<std::chrono::microseconds>(time) / STEPS);
      progress(segment.size / STEPS);
    }
    progress(segment.size % STEPS);
    record.add(segment);
    return true;
  };
}

SegmentedTransfer::Helpers helpers(WorkerPool &pool, Record &record,
                                   milliseconds time, unsigned allowed = 8)
{
  return {&pool, [&record, time] { return slow_stream(record, time); },
          [allowed] { return allowed; }};
}

std::multiset<uint64_t> offsets_up_to(uint64_t size, uint64_t step)
{
  std::multiset<uint64_t> offsets;
  for (uint64_t offset = 0; offset < size; offset += step)
    offsets.insert(offset);
  return offsets;
}

const std::function<bool()> NEVER = [] { return false; };
} // namespace

TEST(SegmentedTransferTests, TheSegmentsCoverTheFileWithoutGapOrOverlap)
{
  const std::vector<Segment> segments = segments_of(10 * KIB + 5, 4 * KIB);

  ASSERT_EQ(segments.size(), 3u);
  EXPECT_EQ(segments[0].offset, 0u);
  EXPECT_EQ(segments[1].offset, 4 * KIB);
  EXPECT_EQ(segments[2].offset, 8 * KIB);
  EXPECT_EQ(segments[2].size, 2 * KIB + 5);
  EXPECT_TRUE(segments_of(0, 4 * KIB).empty());
  EXPECT_EQ(segments_of(4 * KIB, 4 * KIB).size(), 1u);
}

TEST(SegmentedTransferTests,
     ThePolicyAsksForSizeTimeAndGain) // [SegmentedTransferTests.md#policy]
{
  SegmentPolicy policy;

  EXPECT_FALSE(policy.segmented(64 * SegmentPolicy::MIB - 1));
  EXPECT_TRUE(policy.segmented(64 * SegmentPolicy::MIB));
  EXPECT_TRUE(policy.worth_help(30 * SegmentPolicy::MIB, SegmentPolicy::MIB));
  EXPECT_FALSE(
      policy.worth_help(30 * SegmentPolicy::MIB - 1, SegmentPolicy::MIB));
  EXPECT_FALSE(policy.worth_help(30 * SegmentPolicy::MIB, 0))
      << "without a measured rate nobody is called";
  EXPECT_TRUE(policy.gained(100, 120));
  EXPECT_FALSE(policy.gained(100, 119));
  policy.rate_limit = SegmentPolicy::MIB;
  EXPECT_FALSE(
      policy.worth_help(300 * SegmentPolicy::MIB, 0.95 * SegmentPolicy::MIB))
      << "a transfer at its limit gets no further stream";
  EXPECT_TRUE(
      policy.worth_help(300 * SegmentPolicy::MIB, 0.5 * SegmentPolicy::MIB));
}

TEST(SegmentedTransferTests, WithoutHelpersTheOwnerTransfersEverythingInOrder)
{
  std::vector<uint64_t> order;
  SegmentedTransfer transfer(5 * KIB, eager());

  const bool done = transfer.run(
      [&order](const Segment &segment,
               const SegmentedTransfer::Progress &progress) {
        order.push_back(segment.offset);
        progress(segment.size);
        return true;
      },
      {}, NEVER);

  EXPECT_TRUE(done);
  EXPECT_EQ(order, (std::vector<uint64_t>{0, KIB, 2 * KIB, 3 * KIB, 4 * KIB}));
  EXPECT_EQ(transfer.transferred(), 5 * KIB);
  EXPECT_EQ(transfer.stats().most_streams, 1u);
}

TEST(
    SegmentedTransferTests,
    HelpersTakeSegmentsAndEachSegmentIsTransferredOnce) // [SegmentedTransferTests.md#helpers]
{
  WorkerPool pool(3);
  Record record;
  SegmentedTransfer transfer(60 * KIB, eager());

  const bool done =
      transfer.run(slow_stream(record, milliseconds(10)),
                   helpers(pool, record, milliseconds(10)), NEVER);

  EXPECT_TRUE(done);
  EXPECT_EQ(record.offsets(), offsets_up_to(60 * KIB, KIB));
  EXPECT_EQ(transfer.transferred(), 60 * KIB);
  EXPECT_GT(record.threads(), 1u) << "nobody helped";
  EXPECT_GT(transfer.stats().helper_segments, 0u);
  EXPECT_GT(transfer.stats().most_streams, 1u);
}

TEST(SegmentedTransferTests,
     ABusyPoolLeavesTheOwnerAlone) // [SegmentedTransferTests.md#busy-pool]
{
  WorkerPool pool(1);
  std::atomic<bool> release{false};
  pool.submit([&release] {
    while (!release)
      std::this_thread::sleep_for(milliseconds(1));
  });
  Record record;
  SegmentedTransfer transfer(10 * KIB, eager());

  const bool done = transfer.run(slow_stream(record, milliseconds(2)),
                                 helpers(pool, record, milliseconds(2)), NEVER);
  release = true;

  EXPECT_TRUE(done);
  EXPECT_EQ(record.offsets(), offsets_up_to(10 * KIB, KIB));
  EXPECT_EQ(record.threads(), 1u);
}

TEST(
    SegmentedTransferTests,
    AHelperThatCannotOpenAStreamIsDoneWithout) // [SegmentedTransferTests.md#no-stream]
{
  WorkerPool pool(2);
  Record record;
  std::atomic<int> asked{0};
  SegmentedTransfer transfer(20 * KIB, eager());

  const bool done = transfer.run(slow_stream(record, milliseconds(5)),
                                 {&pool,
                                  [&asked] {
                                    ++asked;
                                    return SegmentedTransfer::Stream();
                                  },
                                  [] { return 4u; }},
                                 NEVER);
  pool.wait_idle();

  EXPECT_TRUE(done);
  EXPECT_EQ(record.offsets(), offsets_up_to(20 * KIB, KIB));
  EXPECT_EQ(record.threads(), 1u);
  EXPECT_GT(asked.load(), 0);
}

TEST(
    SegmentedTransferTests,
    AFailingSegmentFailsTheWholeTransfer) // [SegmentedTransferTests.md#failure]
{
  WorkerPool pool(2);
  Record record;
  std::atomic<int> helper_segments{0};
  SegmentedTransfer transfer(200 * KIB, eager());

  const bool done =
      transfer.run(slow_stream(record, milliseconds(5)),
                   {&pool,
                    [&helper_segments] {
                      return [&helper_segments](
                                 const Segment &segment,
                                 const SegmentedTransfer::Progress &progress) {
                        std::this_thread::sleep_for(milliseconds(5));
                        progress(segment.size);
                        return ++helper_segments < 1;
                      };
                    },
                    [] { return 1u; }},
                   NEVER);
  pool.wait_idle();

  EXPECT_FALSE(done);
  EXPECT_EQ(helper_segments.load(), 1);
  EXPECT_LT(record.offsets().size(), 20u)
      << "the owner went on although a segment had failed";
}

TEST(
    SegmentedTransferTests,
    AStopEndsTheTransferAfterTheSegmentsUnderWay) // [SegmentedTransferTests.md#stop]
{
  WorkerPool pool(2);
  Record record;
  std::atomic<bool> stop{false};
  SegmentedTransfer transfer(1000 * KIB, eager());
  std::thread stopper([&stop] {
    std::this_thread::sleep_for(milliseconds(60));
    stop = true;
  });

  const bool done = transfer.run(slow_stream(record, milliseconds(5)),
                                 helpers(pool, record, milliseconds(5)),
                                 [&stop] { return stop.load(); });
  const std::size_t at_return = record.offsets().size();
  stopper.join();
  pool.wait_idle();

  EXPECT_FALSE(done);
  EXPECT_LT(at_return, 200u);
  EXPECT_EQ(record.offsets().size(), at_return)
      << "a segment was still under way when run() returned";
}

TEST(SegmentedTransferTests,
     AHelperThatBringsNothingIsSentAway) // [SegmentedTransferTests.md#no-gain]
{
  WorkerPool pool(3);
  std::mutex line;
  const auto narrow_stream = [&line] {
    return [&line](const Segment &segment,
                   const SegmentedTransfer::Progress &progress) {
      const std::lock_guard lock(line);
      std::this_thread::sleep_for(
          milliseconds(50)); // [SegmentedTransferTests.md#no-gain]
      progress(segment.size);
      return true;
    };
  };
  SegmentedTransfer transfer(30 * KIB, eager());

  const bool done = transfer.run(
      narrow_stream(), {&pool, narrow_stream, [] { return 8u; }}, NEVER);

  EXPECT_TRUE(done);
  EXPECT_EQ(transfer.transferred(), 30 * KIB);
  EXPECT_GE(transfer.stats().helpers_dismissed, 1u);
  EXPECT_LE(transfer.stats().most_streams, 2u)
      << "more helpers were called although the first brought nothing";
}

TEST(
    SegmentedTransferTests,
    HelpersThatBringSomethingStayAndMoreAreCalled) // [SegmentedTransferTests.md#gain]
{
  WorkerPool pool(4);
  Record record;
  SegmentedTransfer transfer(120 * KIB, eager());

  const bool done =
      transfer.run(slow_stream(record, milliseconds(40)),
                   helpers(pool, record, milliseconds(40), 3), NEVER);

  EXPECT_TRUE(done);
  EXPECT_GE(transfer.stats().most_streams, 3u);
  EXPECT_LE(transfer.stats().most_streams, 4u) << "more than were allowed";
}

TEST(
    SegmentedTransferTests,
    HelpersLeaveWhenTheyAreNoLongerAllowed) // [SegmentedTransferTests.md#allowed]
{
  WorkerPool pool(3);
  Record record;
  std::atomic<unsigned> allowed{2};
  std::atomic<int> helper_segments_after{0};
  std::atomic<bool> withdrawn{false};
  SegmentedTransfer transfer(400 * KIB, eager());
  std::thread withdraw([&] {
    std::this_thread::sleep_for(milliseconds(150));
    allowed = 0;
    std::this_thread::sleep_for(milliseconds(50));
    withdrawn = true;
  });

  const bool done =
      transfer.run(slow_stream(record, milliseconds(5)),
                   {&pool,
                    [&] {
                      return [&](const Segment &segment,
                                 const SegmentedTransfer::Progress &progress) {
                        std::this_thread::sleep_for(milliseconds(5));
                        record.add(segment);
                        progress(segment.size);
                        helper_segments_after += withdrawn ? 1 : 0;
                        return true;
                      };
                    },
                    [&allowed] { return allowed.load(); }},
                   NEVER);
  withdraw.join();

  EXPECT_TRUE(done);
  EXPECT_EQ(record.offsets(), offsets_up_to(400 * KIB, KIB));
  EXPECT_EQ(helper_segments_after.load(), 0)
      << "a helper went on after the permission was withdrawn";
}

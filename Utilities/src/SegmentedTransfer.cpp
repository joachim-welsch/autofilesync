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
module;
#include <UtilitiesConfig.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>
module utilities.segmented_transfer;

namespace Utilities {

namespace {
using Clock = std::chrono::steady_clock;
constexpr unsigned PERCENT = 100;
constexpr unsigned AT_THE_LIMIT_PERCENT =
    90;                          // [SegmentedTransfer.md#SegmentPolicy]
constexpr int TRIAL_WINDOWS = 2; // [SegmentedTransfer.md#trial]
} // namespace

std::vector<Segment> segments_of(uint64_t size, uint64_t segment_size)
{
  std::vector<Segment> segments;
  for (uint64_t offset = 0; segment_size > 0 && offset < size;
       offset += segment_size)
    segments.push_back({offset, std::min(segment_size, size - offset)});
  return segments;
}

bool SegmentPolicy::segmented(uint64_t size) const
{
  return size >= min_size && size > segment_size;
}

bool SegmentPolicy::worth_help(uint64_t remaining,
                               double bytes_per_second) const
{
  if (bytes_per_second <= 0)
    return false;
  if (rate_limit > 0 &&
      bytes_per_second * PERCENT >=
          static_cast<double>(rate_limit) * AT_THE_LIMIT_PERCENT)
    return false;
  return static_cast<double>(remaining) / bytes_per_second >=
         static_cast<double>(min_remaining.count());
}

bool SegmentPolicy::gained(double rate_before, double rate_with) const
{
  return rate_with * PERCENT >= rate_before * (PERCENT + gain_percent);
}

struct SegmentedTransfer::State { // [SegmentedTransfer.md#shared-state]
  std::mutex mutex;
  std::condition_variable changed;
  std::vector<Segment> segments;
  std::size_t next = 0;
  std::size_t done = 0;
  unsigned under_way = 0;
  unsigned helpers = 0;
  unsigned helper_streams = 0;
  unsigned wanted = 0;
  bool failed = false;
  bool closed = false;
  Stats stats;
  std::function<bool()> stopping;
  std::atomic<uint64_t> transferred{0};

  std::optional<Segment> claim(bool helper)
  {
    const std::lock_guard lock(mutex);
    if (closed || failed || next >= segments.size() || (stopping && stopping()))
      return std::nullopt;
    stats.most_streams = std::max(stats.most_streams, ++under_way);
    stats.helper_segments += helper ? 1 : 0;
    return segments[next++];
  }
  void finished(bool ok)
  {
    const std::lock_guard lock(mutex);
    --under_way;
    failed = failed || !ok;
    done += ok ? 1 : 0;
    changed
        .notify_all(); // notified under the lock: the owner may leave at once
  }
  bool leaves(const std::function<unsigned()>
                  &allowed) // [SegmentedTransfer.md#Helpers]
  {
    const std::lock_guard lock(mutex);
    return leaves_locked(allowed);
  }
  bool joins(const std::function<unsigned()>
                 &allowed) // [SegmentedTransfer.md#owner-waits]
  {
    const std::lock_guard lock(mutex);
    if (leaves_locked(allowed))
      return false;
    ++helper_streams;
    return true;
  }
  void stream_closed()
  {
    const std::lock_guard lock(mutex);
    --helper_streams;
    changed.notify_all();
  }
  bool leaves_locked(const std::function<unsigned()> &allowed)
  {
    if (!closed && !failed &&
        helpers <= std::min(wanted, allowed ? allowed() : wanted))
      return false;
    --helpers;
    return true;
  }
  void left()
  {
    const std::lock_guard lock(mutex);
    --helpers;
  }
  void dismiss_one()
  {
    const std::lock_guard lock(mutex);
    wanted -= wanted > 0 ? 1 : 0;
    ++stats.helpers_dismissed;
  }
};

class SegmentedTransfer::UnderWay { // [SegmentedTransfer.md#exceptions]
  State &state_;
  bool ok_ = false;

public:
  explicit UnderWay(State &state) : state_(state) {}
  ~UnderWay() { state_.finished(ok_); }
  UnderWay(const UnderWay &) = delete;
  UnderWay &operator=(const UnderWay &) = delete;
  bool result(bool ok) { return ok_ = ok; }
};

class SegmentedTransfer::Closing { // [SegmentedTransfer.md#owner-waits]
  State &state_;

public:
  explicit Closing(State &state) : state_(state) {}
  ~Closing()
  {
    std::unique_lock lock(state_.mutex);
    state_.closed = true;
    state_.changed.wait(lock, [this] {
      return state_.under_way == 0 && state_.helper_streams == 0;
    });
    state_.stopping = nullptr;
  }
  Closing(const Closing &) = delete;
  Closing &operator=(const Closing &) = delete;
};

class SegmentedTransfer::HelperStream { // [SegmentedTransfer.md#owner-waits]
  State &state_;

public:
  explicit HelperStream(State &state) : state_(state) {}
  ~HelperStream() { state_.stream_closed(); }
  HelperStream(const HelperStream &) = delete;
  HelperStream &operator=(const HelperStream &) = delete;
};

SegmentedTransfer::SegmentedTransfer(uint64_t size, const SegmentPolicy &policy)
    : state_(std::make_shared<State>()), policy_(policy), size_(size)
{
  state_->segments = segments_of(size, policy.segment_size);
}

uint64_t SegmentedTransfer::transferred() const
{
  return state_->transferred.load();
}

SegmentedTransfer::Stats SegmentedTransfer::stats() const
{
  const std::lock_guard lock(state_->mutex);
  return state_->stats;
}

uint64_t SegmentedTransfer::remaining() const
{
  const std::lock_guard lock(state_->mutex);
  return state_->next < state_->segments.size()
             ? size_ - state_->segments[state_->next].offset
             : 0;
}

void SegmentedTransfer::help(
    std::shared_ptr<State> state, std::function<Stream()> open,
    std::function<unsigned()> allowed) // [SegmentedTransfer.md#Helpers]
{
  const Progress progress = [&state](uint64_t added) {
    state->transferred += added;
  };
  if (!state->joins(allowed))
    return;
  bool present = true;
  {
    const HelperStream open_stream(*state);
    Stream stream = open ? open() : Stream();
    while (present && stream) {
      const std::optional<Segment> segment = state->claim(true);
      if (!segment)
        break;
      {
        UnderWay under_way(*state);
        under_way.result(stream(*segment, progress));
      }
      present = !state->leaves(allowed);
    }
  }
  if (present)
    state->left();
}

bool SegmentedTransfer::recruit(const Helpers &helpers)
{
  State &state = *state_;
  {
    const std::lock_guard lock(state.mutex);
    if (state.helpers >= (helpers.allowed ? helpers.allowed() : 0u))
      return false;
    ++state.helpers;
    ++state.wanted;
  }
  if (helpers.pool->try_submit(
          [state = state_, open = helpers.open, allowed = helpers.allowed] {
            help(state, open, allowed);
          })) // [WorkerPool.md#try_submit]
    return true;
  const std::lock_guard lock(state.mutex);
  --state.helpers;
  --state.wanted;
  return false;
}

class SegmentedTransfer::Recruiting { // [SegmentedTransfer.md#trial]
  SegmentedTransfer &transfer_;
  const Helpers &helpers_;
  bool settled_;
  bool on_trial_ = false;
  int windows_ = 0;
  double base_ = 0;

public:
  Recruiting(SegmentedTransfer &transfer, const Helpers &helpers)
      : transfer_(transfer), helpers_(helpers),
        settled_(helpers.pool == nullptr || !helpers.open)
  {
  }
  void after_segment(double rate)
  {
    if (settled_ || (on_trial_ && --windows_ > 0))
      return;
    if (std::exchange(on_trial_, false) &&
        !transfer_.policy_.gained(base_, rate)) {
      transfer_.state_->dismiss_one();
      settled_ = true;
      return;
    }
    base_ = rate;
    if (transfer_.policy_.worth_help(transfer_.remaining(), rate) &&
        transfer_.recruit(helpers_)) {
      on_trial_ = true;
      windows_ = TRIAL_WINDOWS;
    }
  }
};

bool SegmentedTransfer::run(Stream own, const Helpers &helpers,
                            const std::function<bool()> &stopping)
{
  State &state = *state_;
  {
    const std::lock_guard lock(state.mutex);
    state.stopping = stopping;
  }
  const Progress progress = [&state](uint64_t added) {
    state.transferred += added;
  };
  Recruiting recruiting(*this, helpers);
  {
    const Closing closing(state);
    while (const std::optional<Segment> segment = state.claim(false)) {
      const Clock::time_point start = Clock::now();
      const uint64_t before = state.transferred.load();
      {
        UnderWay under_way(state);
        if (!under_way.result(own(*segment, progress)))
          break;
      }
      const double seconds =
          std::chrono::duration<double>(Clock::now() - start).count();
      recruiting.after_segment(
          seconds > 0
              ? static_cast<double>(state.transferred.load() - before) / seconds
              : 0);
    }
  }
  const std::lock_guard lock(state.mutex);
  return !state.failed && state.done == state.segments.size();
}

} // namespace Utilities

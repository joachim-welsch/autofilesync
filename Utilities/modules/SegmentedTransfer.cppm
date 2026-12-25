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

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>
export module utilities.segmented_transfer;
export import utilities.worker_pool;

export namespace Utilities {

struct Segment { // [SegmentedTransfer.md#Segment]
  uint64_t offset = 0;
  uint64_t size = 0;
};

std::vector<Segment>
segments_of(uint64_t size,
            uint64_t segment_size); // [SegmentedTransfer.md#Segment]

struct SegmentPolicy { // [SegmentedTransfer.md#SegmentPolicy]
  static constexpr uint64_t MIB = 1024 * 1024;
  uint64_t segment_size = 8 * MIB;
  uint64_t min_size = 64 * MIB;
  std::chrono::seconds min_remaining{30};
  unsigned gain_percent = 20;
  uint64_t rate_limit = 0;
  bool segmented(uint64_t size) const;
  bool worth_help(uint64_t remaining, double bytes_per_second) const;
  bool gained(double rate_before, double rate_with) const;
};

class SegmentedTransfer { // [SegmentedTransfer.md#SegmentedTransfer]
public:
  using Progress = std::function<void(uint64_t added)>;
  using Stream = MoveOnlyFunction<bool(const Segment &, const Progress &)>;
  struct Helpers { // [SegmentedTransfer.md#Helpers]
    WorkerPool *pool = nullptr;
    std::function<Stream()> open;
    std::function<unsigned()> allowed;
  };
  struct Stats { // [SegmentedTransfer.md#Stats]
    unsigned most_streams = 1;
    unsigned helpers_dismissed = 0;
    unsigned helper_segments = 0;
  };
  SegmentedTransfer(uint64_t size, const SegmentPolicy &policy);
  [[nodiscard]] bool run(Stream own, const Helpers &helpers,
                         const std::function<bool()> &stopping);
  uint64_t transferred() const; // [SegmentedTransfer.md#transferred]
  Stats stats() const;

private:
  struct State;
  class UnderWay;
  class Closing;
  class HelperStream;
  class Recruiting;
  static void help(std::shared_ptr<State> state, std::function<Stream()> open,
                   std::function<unsigned()> allowed);
  [[nodiscard]] bool recruit(const Helpers &helpers);
  uint64_t remaining() const;
  std::shared_ptr<State> state_; // [SegmentedTransfer.md#shared-state]
  SegmentPolicy policy_;
  uint64_t size_;
};

} // namespace Utilities

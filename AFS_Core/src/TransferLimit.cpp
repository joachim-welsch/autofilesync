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
#include <algorithm>
#include <thread>
#include <mutex>
#include <chrono>
#include <cstdint>
module afs_core.transfer_limit;
import afs_core.config;
import afs_core.synchronize;

namespace AFS_Core {

namespace transfer_limit {

namespace {
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;
constexpr milliseconds SLICE{100}; // [TransferLimit.md#pace]
constexpr uint64_t MILLISECONDS_PER_SECOND = 1000;

std::mutex line_mutex; // [TransferLimit.md#pace]
Clock::time_point line_paid_until = Clock::now();
thread_local uint64_t seen = 0;

Clock::time_point paid_off(uint64_t bytes, Clock::time_point now)
{
  const std::lock_guard<std::mutex> lock(line_mutex);
  line_paid_until =
      std::max(line_paid_until, now) + time_for(bytes, bytes_per_second());
  return line_paid_until;
}

void wait(milliseconds time)
{
  for (milliseconds waited{0}; waited < time && !Synchronize::stopping();
       waited += SLICE)
    std::this_thread::sleep_for(std::min(SLICE, time - waited));
}
} // namespace

uint64_t bytes_per_second() // [TransferLimit.md#bytes_per_second]
{
  return Config::instance().settings().transfer_limit_kb() * BYTES_PER_KB;
}

milliseconds time_for(uint64_t bytes,
                      uint64_t limit) // [TransferLimit.md#time_for]
{
  if (limit == 0)
    return milliseconds(0);
  return milliseconds(bytes / limit * MILLISECONDS_PER_SECOND +
                      bytes % limit * MILLISECONDS_PER_SECOND / limit);
}

void pace(uint64_t transferred) // [TransferLimit.md#pace]
{
  const uint64_t added = transferred >= seen ? transferred - seen : transferred;
  seen = transferred;
  spend(added);
}

void spend(uint64_t bytes) // [TransferLimit.md#spend]
{
  const Clock::time_point now = Clock::now();
  wait(std::chrono::duration_cast<milliseconds>(paid_off(bytes, now) - now));
}

} // namespace transfer_limit

} // namespace AFS_Core

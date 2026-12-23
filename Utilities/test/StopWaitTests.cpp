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
#include <chrono>
#include <stop_token>
#include <thread>
#include <UtilitiesConfig.h>
import utilities.stop_wait;

using namespace AFS_Core;
using namespace std::chrono_literals;

namespace {
constexpr auto LONG_WAIT = 30s;
constexpr auto PROMPT =
    5s; // far below LONG_WAIT, generous for a loaded machine

std::chrono::steady_clock::duration time_of(const auto &action)
{
  const auto start = std::chrono::steady_clock::now();
  action();
  return std::chrono::steady_clock::now() - start;
}
} // namespace

TEST(StopWaitTests, WaitsForTheTimeWithoutAStopRequest) // [StopWait.md#passed]
{
  std::stop_source source;
  bool passed = false;
  const auto waited =
      time_of([&] { passed = stop_wait::passed(source.get_token(), 50ms); });
  EXPECT_TRUE(passed);
  EXPECT_GE(waited, 50ms);
}

TEST(StopWaitTests, ATokenWithoutSourceMakesItAPlainWait)
{
  EXPECT_TRUE(stop_wait::passed(std::stop_token(), 10ms));
}

TEST(StopWaitTests, AnEarlierStopRequestEndsItAtOnce)
{
  std::stop_source source;
  source.request_stop();
  bool passed = true;
  const auto waited = time_of(
      [&] { passed = stop_wait::passed(source.get_token(), LONG_WAIT); });
  EXPECT_FALSE(passed);
  EXPECT_LT(waited, PROMPT);
}

TEST(StopWaitTests, AStopRequestDuringTheWaitEndsIt)
{
  std::stop_source source;
  bool passed = true;
  std::jthread stopper([&source] {
    std::this_thread::sleep_for(50ms);
    source.request_stop();
  });
  const auto waited = time_of(
      [&] { passed = stop_wait::passed(source.get_token(), LONG_WAIT); });
  EXPECT_FALSE(passed);
  EXPECT_LT(waited, PROMPT);
}

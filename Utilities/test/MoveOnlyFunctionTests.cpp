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

#include <memory>
#include <utility>
import utilities.move_only_function;

using namespace Utilities;

TEST(MoveOnlyFunctionTests, OwnsACallableThatCannotBeCopied) // [MoveOnlyFunction.md#MoveOnlyFunction]
{
  MoveOnlyFunction<int(int)> add{[base = std::make_unique<int>(40)](int value) { return *base + value; }};
  EXPECT_EQ(add(2), 42);
}

TEST(MoveOnlyFunctionTests, IsEmptyWhenDefaultConstructed)
{
  EXPECT_FALSE(MoveOnlyFunction<void()>{});
  EXPECT_FALSE(MoveOnlyFunction<void()>{nullptr});
}

TEST(MoveOnlyFunctionTests, TakesTheCallableAlongWhenMoved)
{
  MoveOnlyFunction<int()> source{[value = std::make_unique<int>(7)] { return *value; }};
  MoveOnlyFunction<int()> target{std::move(source)};
  EXPECT_TRUE(target);
  EXPECT_EQ(target(), 7);
}

TEST(MoveOnlyFunctionTests, CallsAMutableCallable)
{
  MoveOnlyFunction<int()> count{[calls = std::make_unique<int>(0)]() mutable { return ++*calls; }};
  count();
  EXPECT_EQ(count(), 2);
}

TEST(MoveOnlyFunctionTests, PassesReferenceArguments)
{
  MoveOnlyFunction<void(int &)> increment{[](int &value) { ++value; }};
  int value = 1;
  increment(value);
  EXPECT_EQ(value, 2);
}

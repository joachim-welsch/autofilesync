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
import utilities.c_handle;

using namespace Utilities;

namespace {
struct Thing {
  int *released;
};

void release_thing(Thing *thing) { ++*thing->released; }
int release_and_report(Thing *thing)
{
  ++*thing->released;
  return 0;
}
} // namespace

TEST(CHandleTests, TheFunctionIsCalledOnceWhenTheHandleEnds)
{
  int released = 0;
  Thing thing{&released};
  {
    const CHandle<Thing, release_thing> handle(&thing);
    EXPECT_EQ(released, 0);
  }
  EXPECT_EQ(released, 1);
}

TEST(CHandleTests, AnEmptyHandleCallsNothing)
{
  const CHandle<Thing, release_thing> handle;
  EXPECT_FALSE(handle);
}

TEST(CHandleTests, AFunctionThatReturnsSomethingServesAsWell)
{
  int released = 0;
  Thing thing{&released};
  CHandle<Thing, release_and_report>(&thing).reset();
  EXPECT_EQ(released, 1);
}

TEST(CHandleTests, TheHandleIsAsSmallAsAPointer) // [CHandle.md#Released]
{
  static_assert(sizeof(CHandle<Thing, release_thing>) == sizeof(Thing *));
  static_assert(sizeof(std::unique_ptr<Thing, void (*)(Thing *)>) >
                sizeof(Thing *));
}

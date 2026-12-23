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
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <format>
#include <optional>
#include <string>
import utilities.calendar_time;

using namespace Utilities;
using namespace std::chrono;

namespace {
constexpr std::time_t WINTER = 1794677517; // 2026-11-14T17:31:57Z
constexpr std::time_t SUMMER = 1783013517; // 2026-07-02T17:31:57Z

#ifndef _WIN32
class ZoneOfTheTest { // [CalendarTimeTests.md#zone]
public:
  explicit ZoneOfTheTest(const char *zone)
  {
    if (const char *before = std::getenv("TZ"))
      before_ = before;
    setenv("TZ", zone, 1);
    tzset();
  }
  ~ZoneOfTheTest()
  {
    if (before_)
      setenv("TZ", before_->c_str(), 1);
    else
      unsetenv("TZ");
    tzset();
  }
  ZoneOfTheTest(const ZoneOfTheTest &) = delete;
  ZoneOfTheTest &operator=(const ZoneOfTheTest &) = delete;

private:
  std::optional<std::string> before_;
};

std::string local_text(std::time_t time)
{
  return std::format("{:%F %T}",
                     calendar_time::local(system_clock::from_time_t(time)));
}
#endif
} // namespace

#ifndef _WIN32
TEST(CalendarTimeTests, LocalFollowsTheZoneWithItsSummerTime)
{
  const ZoneOfTheTest zone("Europe/Berlin");

  EXPECT_EQ(local_text(WINTER), "2026-11-14 18:31:57");
  EXPECT_EQ(local_text(SUMMER), "2026-07-02 19:31:57");
}

TEST(CalendarTimeTests, LocalCrossesTheDateLine)
{
  const ZoneOfTheTest zone("Pacific/Auckland");

  EXPECT_EQ(local_text(WINTER), "2026-11-15 06:31:57");
}
#endif

TEST(CalendarTimeTests, LocalAgreesWithTheCLibrary)
{
  std::tm parts{};
#ifdef _WIN32
  localtime_s(&parts, &SUMMER);
#else
  localtime_r(&SUMMER, &parts);
#endif
  char expected[32];
  std::strftime(expected, sizeof expected, "%Y-%m-%d %H:%M:%S", &parts);

  EXPECT_EQ(std::format("{:%F %T}", calendar_time::local(
                                        system_clock::from_time_t(SUMMER))),
            expected);
}

TEST(CalendarTimeTests,
     LocalKeepsWholeSecondsForTheCallerToAddTheRest) // [CalendarTime.md#local]
{
  const auto time = system_clock::from_time_t(WINTER) + milliseconds(42);
  const auto second = floor<seconds>(time);

  const std::string text =
      std::format("{:%S}", calendar_time::local(second) +
                               floor<milliseconds>(time - second));

  EXPECT_EQ(text, "57.042");
  EXPECT_EQ(calendar_time::local(time), calendar_time::local(second));
}

TEST(CalendarTimeTests, IsoUtcWritesWhatTheCloudServicesExpect)
{
  EXPECT_EQ(calendar_time::iso_utc(WINTER), "2026-11-14T17:31:57Z");
  EXPECT_EQ(calendar_time::iso_utc(0), "1970-01-01T00:00:00Z");
  EXPECT_EQ(calendar_time::iso_utc(951782400), "2000-02-29T00:00:00Z");
}

TEST(CalendarTimeTests, FromIsoUtcReadsWithAndWithoutFraction)
{
  EXPECT_EQ(calendar_time::from_iso_utc("2026-11-14T17:31:57Z"), WINTER);
  EXPECT_EQ(calendar_time::from_iso_utc("2026-11-14T17:31:57.000Z"), WINTER);
  EXPECT_EQ(calendar_time::from_iso_utc("2000-02-29T00:00:00Z"), 951782400);
  EXPECT_EQ(calendar_time::from_iso_utc("1969-12-31T23:59:59Z"), -1);
}

TEST(CalendarTimeTests, FromIsoUtcGivesZeroForWhatIsNoTime)
{
  EXPECT_EQ(calendar_time::from_iso_utc(""), 0);
  EXPECT_EQ(calendar_time::from_iso_utc("yesterday"), 0);
  EXPECT_EQ(calendar_time::from_iso_utc("2026-11-14"), 0);
  EXPECT_EQ(calendar_time::from_iso_utc("2026-13-14T17:31:57Z"), 0);
}

TEST(CalendarTimeTests, UtcIsThePointInTimeInSeconds)
{
  EXPECT_EQ(std::format("{:%a, %d %b %Y %T} +0000", calendar_time::utc(WINTER)),
            "Sat, 14 Nov 2026 17:31:57 +0000");
}

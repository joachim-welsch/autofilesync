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
#include <chrono>
#include <ctime>
#include <format>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
module utilities.calendar_time;

namespace Utilities {

namespace calendar_time {

namespace {
using namespace std::chrono;

bool local_parts(std::time_t time, std::tm &parts)
{
#ifdef _WIN32
  return localtime_s(&parts, &time) == 0;
#else
  return localtime_r(&time, &parts) != nullptr;
#endif
}

template <typename Days> auto on_day(const std::tm &parts)
{
  return Days(year(parts.tm_year + 1900) / (parts.tm_mon + 1) / parts.tm_mday) +
         hours(parts.tm_hour) + minutes(parts.tm_min) + seconds(parts.tm_sec);
}
} // namespace

local_seconds local(system_clock::time_point time) // [CalendarTime.md#local]
{
  const sys_seconds second = floor<seconds>(time);
  std::tm parts{};
  return local_parts(system_clock::to_time_t(second), parts)
             ? on_day<local_days>(parts)
             : local_seconds(second.time_since_epoch());
}

sys_seconds utc(std::time_t time) { return sys_seconds(seconds(time)); }

std::string iso_utc(std::time_t time) // [CalendarTime.md#iso_utc]
{
  return std::format("{:%FT%TZ}", utc(time));
}

std::time_t from_iso_utc(const std::string &text) // [CalendarTime.md#iso_utc]
{
  constexpr std::string_view SHAPE = "0000-00-00T00:00:00";
  if (text.size() < SHAPE.size())
    return 0; // [CalendarTime.md#iso_utc] std::get_time accepts a date alone
  std::tm parts{};
  std::istringstream in(text);
  in >> std::get_time(&parts, "%Y-%m-%dT%H:%M:%S");
  return in.fail() ? 0 : on_day<sys_days>(parts).time_since_epoch().count();
}
} // namespace calendar_time

} // namespace Utilities

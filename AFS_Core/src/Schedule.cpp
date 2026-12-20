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
#include <ctime>
#include <chrono>
#include <cstdint>
module afs_core.schedule;

namespace AFS_Core {

namespace {
constexpr int SUNDAY_FIRST_TO_MONDAY_FIRST = 6;

std::tm local_time(std::chrono::system_clock::time_point time)
{
  const std::time_t seconds = std::chrono::system_clock::to_time_t(time);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &seconds);
#else
  localtime_r(&seconds, &local);
#endif
  return local;
}
} // namespace

void Schedule::on(int weekday, bool chosen)
{
  weekdays = static_cast<uint8_t>(chosen ? weekdays | (1u << weekday)
                                         : weekdays & ~(1u << weekday));
}

bool Schedule::allows(int weekday, int minute) const // [Schedule.md#allows]
{
  if (!limited)
    return true;
  if (from_minute <= until_minute)
    return on(weekday) && (from_minute == until_minute ||
                           (minute >= from_minute && minute < until_minute));
  if (minute >= from_minute)
    return on(weekday);
  return minute < until_minute && on((weekday + DAYS_PER_WEEK - 1) %
                                     DAYS_PER_WEEK); // [Schedule.md#window]
}

bool Schedule::allows(std::chrono::system_clock::time_point time)
    const // [Schedule.md#local-time]
{
  const std::tm local = local_time(time);
  return allows((local.tm_wday + SUNDAY_FIRST_TO_MONDAY_FIRST) % DAYS_PER_WEEK,
                local.tm_hour * 60 + local.tm_min);
}

Schedule Schedule::normalized() const // [Schedule.md#normalized]
{
  Schedule valid = *this;
  valid.from_minute %= MINUTES_PER_DAY;
  valid.until_minute %= MINUTES_PER_DAY;
  valid.weekdays &= EVERY_DAY;
  if (valid.weekdays == 0)
    valid.weekdays = EVERY_DAY;
  return valid;
}

} // namespace AFS_Core

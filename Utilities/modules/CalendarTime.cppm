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
#include <string>
export module utilities.calendar_time;

export namespace Utilities {

namespace calendar_time {

std::chrono::local_seconds
local(std::chrono::system_clock::time_point time); // [CalendarTime.md#local]
std::chrono::sys_seconds utc(std::time_t time);
std::string iso_utc(std::time_t time); // [CalendarTime.md#iso_utc]
std::time_t from_iso_utc(const std::string &text);
} // namespace calendar_time

} // namespace Utilities

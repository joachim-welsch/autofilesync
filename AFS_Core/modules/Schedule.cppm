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
#include <UtilitiesConfig.h>
#include <chrono>
#include <cstdint>
export module afs_core.schedule;

export namespace AFS_Core {

struct Schedule {  // [Schedule.md#Schedule]
    static constexpr uint8_t EVERY_DAY = 0x7f;
    static constexpr uint16_t MINUTES_PER_DAY = 24 * 60;
    static constexpr int DAYS_PER_WEEK = 7;
    bool limited = false;
    uint16_t from_minute = 0;  // [Schedule.md#window]
    uint16_t until_minute = 0;
    uint8_t weekdays = EVERY_DAY;  // [Schedule.md#weekdays]
    bool on(int weekday) const { return (weekdays >> weekday) & 1; }
    void on(int weekday, bool chosen);
    bool allows(int weekday, int minute) const;  // [Schedule.md#allows]
    bool allows(std::chrono::system_clock::time_point time) const;  // [Schedule.md#local-time]
    Schedule normalized() const;  // [Schedule.md#normalized]
    bool operator==(const Schedule&) const = default;
};

} // namespace AFS_Core

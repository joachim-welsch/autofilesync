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
#include <cstddef>
export module afs_core.bin_cleanup;

export namespace AFS_Core {

namespace bin_cleanup { // [BinCleanup.md#bin_cleanup]
using Time = std::chrono::system_clock::time_point;
inline constexpr std::chrono::hours INTERVAL{1}; // [BinCleanup.md#INTERVAL]
std::size_t remove_older_than(
    std::chrono::days age,
    Time now =
        std::chrono::system_clock::now()); // [BinCleanup.md#remove_older_than]
void run_if_due();                         // [BinCleanup.md#run_if_due]
} // namespace bin_cleanup

} // namespace AFS_Core

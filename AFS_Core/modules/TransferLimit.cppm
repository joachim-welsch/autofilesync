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
export module afs_core.transfer_limit;

export namespace AFS_Core {

namespace transfer_limit { // [TransferLimit.md#transfer_limit]
inline constexpr uint64_t BYTES_PER_KB = 1024;
uint64_t bytes_per_second(); // [TransferLimit.md#bytes_per_second]
std::chrono::milliseconds
time_for(uint64_t bytes, uint64_t limit); // [TransferLimit.md#time_for]
void pace(uint64_t transferred);          // [TransferLimit.md#pace]
void spend(uint64_t bytes);               // [TransferLimit.md#spend]
} // namespace transfer_limit

} // namespace AFS_Core

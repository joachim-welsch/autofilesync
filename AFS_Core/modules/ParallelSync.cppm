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

#include <string>
#include <vector>
#include <set>
#include <chrono>
#include <memory>
#include <optional>
#include <cstdint>
export module afs_core.parallel_sync;
export import afs_core.sync_item;
export import afs_core.settings;
export import utilities.segmented_transfer;

export namespace AFS_Core {

namespace parallel_sync { // [ParallelSync.md#parallel_sync]
inline constexpr unsigned MIN_WORKERS = 2;
inline constexpr unsigned MAX_AUTOMATIC_WORKERS = 8;
inline constexpr unsigned MAX_WORKERS = 32;
inline constexpr unsigned ITEMS_PER_ACCOUNT = 2; // [ParallelSync.md#admits]
inline constexpr unsigned ITEMS_PER_PHONE = 1;
unsigned automatic_workers(); // [ParallelSync.md#automatic_workers]
unsigned max_workers();       // [ParallelSync.md#max_workers]
unsigned
worker_count(const Settings &settings); // [ParallelSync.md#worker_count]
[[nodiscard]] bool
may_run_together(const SyncItem &one,
                 const SyncItem &other); // [ParallelSync.md#may_run_together]
[[nodiscard]] bool
admits(const std::vector<SyncItem> &running,
       const SyncItem &candidate); // [ParallelSync.md#admits]
unsigned
free_streams(const std::vector<SyncItem> &running,
             const std::string &account); // [ParallelSync.md#free_streams]
SegmentPolicy
segment_policy(const Settings &settings); // [ParallelSync.md#segment_policy]
#ifdef _TEST
void set_segment_policy_for_test(
    std::optional<SegmentPolicy> policy); // [ParallelSync.md#segment_policy]
#endif
} // namespace parallel_sync

} // namespace AFS_Core

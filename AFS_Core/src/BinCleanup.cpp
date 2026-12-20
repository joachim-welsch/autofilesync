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
#include <atomic>
#include <filesystem>
#include <optional>
#include <chrono>
#include <cstddef>
module afs_core.bin_cleanup;
import afs_core.config;
import afs_core.restore;
import utilities.logging;
import utilities.recycle_bin;
import utilities.translation;

namespace AFS_Core {

namespace bin_cleanup {

namespace {
using Clock = std::chrono::steady_clock;
std::atomic<Clock::rep> last_run{0}; // [BinCleanup.md#run_if_due]

bool due()
{
  const Clock::rep now = Clock::now().time_since_epoch().count();
  Clock::rep before = last_run.load();
  const bool waited = before == 0 || Clock::duration(now - before) >= INTERVAL;
  return waited && last_run.compare_exchange_strong(before, now);
}
} // namespace

std::size_t remove_older_than(std::chrono::days age,
                              Time now) // [BinCleanup.md#remove_older_than]
{
  std::size_t count = 0;
  for (const std::filesystem::path &item :
       RecycleBin::instance().list_items()) {
    const std::optional<Time> deleted = restore::deleted_at(item);
    if (deleted && now - *deleted >= age &&
        RecycleBin::instance().remove_item(item))
      ++count;
  }
  return count;
}

void run_if_due() // [BinCleanup.md#run_if_due]
{
  const Settings settings = Config::instance().settings();
  if (settings.delete_mode() != DeleteMode::RecycleBin ||
      settings.recycle_bin_days() == 0 || !due())
    return;
  const std::size_t count =
      remove_older_than(std::chrono::days(settings.recycle_bin_days()));
  if (count > 0)
    log_info(translation::translate(
        "recycle_bin_expired", {std::to_wstring(count),
                                std::to_wstring(settings.recycle_bin_days())}));
}

} // namespace bin_cleanup

} // namespace AFS_Core

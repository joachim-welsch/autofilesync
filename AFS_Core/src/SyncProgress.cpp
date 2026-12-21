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
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>
module afs_core.sync_progress;

namespace AFS_Core {

std::size_t
SyncProgress::open(const std::wstring &item) // [SyncProgress.md#lanes]
{
  const std::lock_guard<std::mutex> lock(mutex_);
  const auto free = std::ranges::find(lanes_, false, &Lane::open);
  if (free == lanes_.end())
    return NO_LANE;
  free->open = true;
  free->item = item;
  free->file.clear();
  free->size = 0;
  free->files = 0;
  free->copied = 0;
  return static_cast<std::size_t>(free - lanes_.begin());
}

void SyncProgress::file(std::size_t lane, const std::wstring &file,
                        uint64_t size,
                        uint64_t files_before) // [SyncProgress.md#file]
{
  if (lane == NO_LANE)
    return;
  const std::lock_guard<std::mutex> lock(mutex_);
  Lane &current = lanes_[lane];
  if (!file.empty())
    current.file = file;
  current.size = size;
  current.files = files_before;
  current.copied = 0;
}

void SyncProgress::copied(std::size_t lane,
                          uint64_t bytes) // [SyncProgress.md#copied]
{
  if (lane != NO_LANE)
    lanes_[lane].copied = bytes;
}

void SyncProgress::close(std::size_t lane,
                         uint64_t files) // [SyncProgress.md#files_done]
{
  const std::lock_guard<std::mutex> lock(mutex_);
  files_done_ += files;
  if (lane != NO_LANE)
    lanes_[lane].open = false;
}

ProgressSnapshot SyncProgress::snapshot() const
{
  const std::lock_guard<std::mutex> lock(mutex_);
  ProgressSnapshot snapshot{files_done_, {}};
  for (std::size_t lane = 0; lane < LANES; ++lane) {
    const Lane &current = lanes_[lane];
    if (!current.open)
      continue;
    snapshot.files_done += current.files;
    snapshot.active.push_back(
        {lane, current.item, current.file, current.size, current.copied});
  }
  return snapshot;
}

} // namespace AFS_Core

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

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>
export module afs_core.sync_progress;

export namespace AFS_Core {

struct ActiveFile { // [SyncProgress.md#ActiveFile]
  std::size_t lane = 0;
  std::wstring item;
  std::wstring file;
  uint64_t size = 0;
  uint64_t copied = 0;
};

struct ProgressSnapshot { // [SyncProgress.md#files_done]
  uint64_t files_done = 0;
  std::vector<ActiveFile> active;
};

class SyncProgress { // [SyncProgress.md#SyncProgress]
public:
  static constexpr std::size_t LANES = 32; // [SyncProgress.md#lanes]
  static constexpr std::size_t NO_LANE = LANES;
  std::size_t open(const std::wstring &item); // [SyncProgress.md#lanes]
  void file(std::size_t lane, const std::wstring &file, uint64_t size,
            uint64_t files_before);              // [SyncProgress.md#file]
  void copied(std::size_t lane, uint64_t bytes); // [SyncProgress.md#copied]
  void close(std::size_t lane, uint64_t files);  // [SyncProgress.md#files_done]
  ProgressSnapshot snapshot() const;

private:
  struct Lane {
    bool open = false;
    std::wstring item;
    std::wstring file;
    uint64_t size = 0;
    uint64_t files = 0;
    std::atomic<uint64_t> copied{0};
  };
  mutable std::mutex mutex_;
  std::array<Lane, LANES> lanes_;
  uint64_t files_done_ = 0;
};

} // namespace AFS_Core

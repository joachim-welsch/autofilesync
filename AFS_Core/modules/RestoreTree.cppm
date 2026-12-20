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
#include <atomic>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
export module afs_core.restore_tree;

export namespace AFS_Core {

struct TreeRestoreResult { // [RestoreTree.md#TreeRestoreResult]
  std::size_t decrypted = 0;
  std::size_t copied = 0;
  std::size_t existing = 0;
  std::size_t versions_left = 0;
  std::size_t failed = 0;
  std::vector<std::wstring> failures;
  std::wstring refusal;
  bool stopped = false;
  bool complete() const { return refusal.empty() && failed == 0 && !stopped; }
};

namespace restore_tree { // [RestoreTree.md#restore_tree]
inline constexpr std::size_t MAX_FAILURES_LISTED =
    20; // [RestoreTree.md#failures]
using Progress = std::function<void(const std::wstring &)>;
TreeRestoreResult run(const std::wstring &encrypted_dir,
                      const std::filesystem::path &destination,
                      bool with_versions, const std::atomic<bool> &stop,
                      const Progress &progress = {}); // [RestoreTree.md#run]
} // namespace restore_tree

} // namespace AFS_Core

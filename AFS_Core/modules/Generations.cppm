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
#include <stop_token>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>
export module afs_core.generations;
export import afs_core.sync_item;

export namespace AFS_Core {

namespace generations { // [Generations.md#generations]
using Names = std::set<std::wstring>;
Names siblings(const std::wstring &file,
               bool remote); // [Generations.md#siblings]
std::vector<uint64_t>
numbers(const std::wstring &file,
        const Names &siblings); // [Generations.md#numbers]
std::wstring next(const std::wstring &file,
                  const Names &siblings); // [Generations.md#next]
std::wstring next(const std::wstring &file, bool remote);
std::vector<std::wstring> surplus(const std::wstring &file,
                                  const Names &siblings,
                                  uint16_t keep); // [Generations.md#surplus]
void prune(const std::wstring &file, bool remote,
           uint16_t keep); // [Generations.md#prune]
std::size_t prune_target(const SyncItem &item,
                         std::stop_token stop); // [Generations.md#prune_target]
} // namespace generations

} // namespace AFS_Core

/*
 * Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of AFS_Desktop, the desktop program of AutoFileSync.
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
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <cstdint>
#include <chrono>
#include <set>
#include <optional>
export module afs_desktop.local_presence;
export import afs_core.sync_item;

export class LocalPresence { // [LocalPresence.md#LocalPresence]
public:
  using Check = std::function<bool(const std::wstring &path, bool must_exist)>;
  explicit LocalPresence(Check check = {}); // [LocalPresence.md#check]
  ~LocalPresence();                         // [LocalPresence.md#end]
  LocalPresence(const LocalPresence &) = delete;
  LocalPresence &operator=(const LocalPresence &) = delete;
  void watch(std::vector<std::wstring> sources,
             std::vector<std::wstring> targets); // [LocalPresence.md#watch]
  void watch(
      const std::vector<AFS_Core::SyncItem> &items); // [LocalPresence.md#watch]
  bool missing(const std::wstring &path,
               bool source) const; // [LocalPresence.md#missing]
  [[nodiscard]] static bool
  remote(const std::wstring &path); // [LocalPresence.md#remote]
private:
  struct State;
  std::shared_ptr<State> state_; // [LocalPresence.md#state]
  static void run(std::shared_ptr<State> state, Check check);
};

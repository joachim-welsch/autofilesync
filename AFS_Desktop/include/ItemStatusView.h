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
#pragma once
#include <wx/wxprec.h>

#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include <optional>
#include <vector>
#include <cstdint>
#include <string>
#include <chrono>
#include <set>
#include <memory>
import afs_core.sync_item;

namespace item_status_view { // [ItemStatusView.md#item_status_view]
struct Cell {
  wxString text;
  std::optional<wxColour> colour; // [ItemStatusView.md#colour]
};
Cell cell(const AFS_Core::SyncItem &item);
wxString symbol(const AFS_Core::SyncItem &item); // [ItemStatusView.md#symbol]
Cell node(const std::vector<AFS_Core::SyncItem> &items,
          bool with_status); // [ItemStatusView.md#node]
wxColour problem_colour();
wxString problem_names(); // [ItemStatusView.md#problem_names]
} // namespace item_status_view

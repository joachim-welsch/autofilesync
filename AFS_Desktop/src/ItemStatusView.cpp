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
#include "ItemStatusView.h"
#include <wx/settings.h>
#include <vector>
#include <UtilitiesConfig.h>
import afs_core.config;
import afs_core.item_status;
import utilities.str_util;

using namespace AFS_Core;

namespace item_status_view {

namespace {
const wxColour PROBLEM_COLOUR(200, 40, 40); // [ItemStatusView.md#colour]
const std::wstring NAME_STATUS_SEPARATOR = L" \u00b7 ";

std::optional<wxColour> colour_of(StatusKind kind)
{
  if (item_status::problem(kind))
    return PROBLEM_COLOUR;
  if (kind == StatusKind::Inactive)
    return wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT);
  return std::nullopt;
}
} // namespace

Cell cell(const SyncItem &item)
{
  const std::optional<ItemStatus> status = item_status::of(item);
  return {item_status::text(item, status),
          colour_of(item_status::kind(item, status))};
}

wxString symbol(const SyncItem &item) // [ItemStatusView.md#symbol]
{
  switch (item_status::kind(item, item_status::of(item))) {
  case StatusKind::Succeeded:
    return L"\u2713";
  case StatusKind::Unreachable:
    return L"\u26A0";
  case StatusKind::Errors:
    return L"\u2717";
  case StatusKind::NeverRun:
    return L"\u25CB";
  default:
    return L"\u2013";
  }
}

Cell node(const std::vector<SyncItem> &items,
          bool with_status) // [ItemStatusView.md#node]
{
  std::vector<std::wstring> parts;
  bool problem = false, inactive = !items.empty();
  for (const SyncItem &item : items) {
    const std::optional<ItemStatus> status = item_status::of(item);
    const StatusKind kind = item_status::kind(item, status);
    problem = problem || item_status::problem(kind);
    inactive = inactive && kind == StatusKind::Inactive;
    parts.push_back(with_status ? item.name() + NAME_STATUS_SEPARATOR +
                                      item_status::text(item, status)
                                : item.name());
  }
  return {util::joined(parts, with_status ? L"; " : L", "),
          colour_of(problem    ? StatusKind::Errors
                    : inactive ? StatusKind::Inactive
                               : StatusKind::Succeeded)};
}

wxColour problem_colour() { return PROBLEM_COLOUR; }

wxString problem_names() // [ItemStatusView.md#problem_names]
{
  std::vector<std::wstring> names;
  for (const SyncItem &item : Config::instance().syncitems())
    if (item_status::problem(item_status::kind(item, item_status::of(item))))
      names.push_back(item.name());
  return util::joined(names, L", ");
}

} // namespace item_status_view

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
#include <wx/treebase.h>
export module afs_desktop.tree_item_data;

extern "C++" {
class wxTreeCtrl;
} // not the wx headers: g++ 15 rejects an interface that reaches wxColour

export class TreeItemData : public wxTreeItemData {
  wxString description_;

public:
  TreeItemData(const wxString &desc) : description_(desc) {}
  void show_info(wxTreeCtrl *tree);
  wxString const &get_desc() const { return description_; }
};

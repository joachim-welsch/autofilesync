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
#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#include <wx/treebase.h>
#include <wx/treectrl.h>
#endif

#include "wx/treectrl.h"
using namespace AFS_Core;
module afs_desktop.tree_item_data;

static inline const wxString bool2_string(bool b) { return b ? "" : "not "; }

void TreeItemData::show_info(wxTreeCtrl *tree)
{
  wxLogMessage("Item '%s': %sselected, %sexpanded, %sbold,\n"
               "%u children (%u immediately under this item).",
               description_, bool2_string(tree->IsSelected(GetId())),
               bool2_string(tree->IsExpanded(GetId())),
               bool2_string(tree->IsBold(GetId())),
               unsigned(tree->GetChildrenCount(GetId())),
               unsigned(tree->GetChildrenCount(GetId(), false)));
}

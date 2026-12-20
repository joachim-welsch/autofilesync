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
#include <wx/treectrl.h>
#endif

#include <string>
#include <vector>
#include <set>
#include <optional>
#include <cstdint>
#include <chrono>
#include <memory>
#include <map>
#include <wx/treebase.h>
import afs_core.sync_item;
import afs_desktop.tree;

class Canvas;

using namespace AFS_Core;

enum class TreeCtrlIcon {
  File,
  FileSelected,
  Folder,
  FolderSelected,
  FolderOpened
};

class TreeCtrl : public wxTreeCtrl {
  enum {
    TreeCtrlIcon_File,
    TreeCtrlIcon_FileSelected,
    TreeCtrlIcon_Folder,
    TreeCtrlIcon_FolderSelected,
    TreeCtrlIcon_FolderOpened
  };

  bool alternate_images_ = false;
  bool alternate_states_ = false;
  bool reverse_sort_ = false;
  int image_size_ = 16;
  wxTreeItemId root_id_;

public:
  TreeCtrl() = default;
  TreeCtrl(Canvas *parent, const wxWindowID id, const wxPoint &pos,
           const wxSize &size, long style);
  virtual ~TreeCtrl() = default;
  void update();
  wxTreeItemId root_id() const;
  wxTreeItemId
  add_location(const wxString &label); // [TreeCtrl.md#add_location]
  static std::vector<std::wstring>
  prefixes(const std::wstring &l); // [TreeCtrl.md#prefixes]
  wxTreeItemId
  add_branch(wxTreeItemId parent, const std::wstring &l, Tree &tree,
             SyncItemType,
             const std::set<std::wstring> &kept); // [TreeCtrl.md#chains]
  wxString folder(wxTreeItemId node) const;       // [TreeCtrl.md#folder]
  std::vector<wxTreeItemId> parents() const;      // [TreeCtrl.md#parents]
private:
  void create_state_image_list(bool del);
  void create_image_list(int size = 16);
  void add_root_item_to_tree();
  wxTreeItemId add_folder(wxTreeItemId parent, const std::wstring &label,
                          std::optional<SyncItemType> end_of);
  void collect_parents(wxTreeItemId node,
                       std::vector<wxTreeItemId> &found) const;
};

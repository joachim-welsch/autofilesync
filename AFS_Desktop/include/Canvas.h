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

#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include <wx/wx.h>
#include <wx/treebase.h>
#endif

#include <string>
#include <vector>
#include <map>
#include <set>
#include <optional>
#ifdef _WXWIDGETS
#include <wx/app.h>
#endif
#include <cstdint>
#include <chrono>
#include <memory>
#include <functional>
import afs_desktop.tree;
import afs_core.sync_item;
import afs_desktop.local_presence;
import afs_core.global;

class TreeCtrl;
class wxTreeEvent;

class Canvas : public wxScrolledWindow {
public:
  Canvas(wxWindow *parent, const wxString &heading);
  virtual ~Canvas() {}
  virtual void on_select_root() = 0;
  virtual bool source() const = 0;
  void update();         // [Canvas.md#update]
  void refresh_status(); // [Canvas.md#refresh_status]
  void presence(const LocalPresence *p) { presence_ = p; }
  std::vector<std::wstring> local_paths() const; // [Canvas.md#missing]
  std::wstring selected_path() const;
  std::vector<std::wstring>
  selected_names() const;                       // [Canvas.md#selected_names]
  std::wstring selected_name() const;           // [Canvas.md#selected_name]
  void fill_context_menu(wxMenu &menu) const;   // [Canvas.md#fill_context_menu]
  void on_dropped(const std::wstring &dropped); // [Canvas.md#on_dropped]
  void other(Canvas *o) { other_ = o; }
  Canvas *other() const { return other_; }
  void deselect();
  bool select_path(const std::wstring &path); // [Canvas.md#select_path]
  bool follow(const std::vector<std::wstring> &names); // [Canvas.md#follow]
protected:
  virtual void add_data_items() = 0;
  void add_node(const AFS_Core::SyncItem &item);
  wxStaticText *heading_ = nullptr;
  TreeCtrl *tree_ctrl_ = nullptr;
  Tree tree_;
  Canvas *other_ = nullptr;

private:
  const LocalPresence *presence_ = nullptr; // [Canvas.md#missing]
  bool missing(wxTreeItemId node) const;
  using Expansion = std::map<std::wstring, bool>;
  std::vector<std::pair<std::wstring, wxTreeItemId>>
      nodes_;                   // [Canvas.md#nodes_]
  bool following_ = false;      // [Canvas.md#following_]
  wxTreeItemId local_;          // [Canvas.md#locations]
  std::set<std::wstring> kept_; // [Canvas.md#kept_]
  std::set<std::wstring> kept_paths() const;
  wxTreeItemId
  location_of(const AFS_Core::SyncItem &item); // [Canvas.md#locations]
  bool is_location(wxTreeItemId node) const;
  std::vector<std::wstring> names_of(wxTreeItemId node) const;
  wxString description(wxTreeItemId node, bool with_status,
                       std::optional<wxColour> *colour = nullptr) const;
  void show_status(wxTreeItemId node);
  void on_item_tooltip(wxTreeEvent &event);   // [Canvas.md#on_item_tooltip]
  void on_item_activated(wxTreeEvent &event); // [Canvas.md#on_item_activated]
  void on_key_down(wxTreeEvent &event);       // [Canvas.md#on_key_down]
  void request(int command);                  // [Canvas.md#request]
  std::wstring folder_of_selection() const;   // [Canvas.md#folder_of_selection]
  void append_open_folder(wxMenu &menu) const;
  void on_open_folder(wxCommandEvent &event);   // [Canvas.md#on_open_folder]
  void on_new_sync_here(wxCommandEvent &event); // [Canvas.md#on_new_sync_here]
  Expansion expansion() const;                  // [Canvas.md#update]
  void restore(const Expansion &expanded);
  void select_at(const wxPoint &screen_point); // [Canvas.md#select_at]
  void
  on_selection_changed(wxTreeEvent &event); // [Canvas.md#on_selection_changed]
  void show_context_menu(const wxPoint &pos);
  void on_right_up(wxMouseEvent &event);
  void on_context_menu(wxContextMenuEvent &event);
  void on_size(wxSizeEvent &event); // [Canvas.md#on_size]

  wxDECLARE_NO_COPY_CLASS(Canvas);
  wxDECLARE_EVENT_TABLE();
};

enum { ID_SCROLLED_WIN = wxID_HIGHEST + 1, ID_SRC_TREE_CTRL };

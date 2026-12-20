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
#endif
#include "wx/listctrl.h"
#include <cstdint>
#include <string>
#include <chrono>
#include <set>
#include <vector>
#include <memory>
#include <optional>
#include <functional>
import afs_desktop.local_presence;

class ListCtrl : public wxListCtrl {
public:
  ListCtrl(wxWindow *parent, const wxWindowID id, const wxPoint &pos,
           const wxSize &size, long style);
  void add_data_items();
  std::wstring get_selected() const;
  void select(const std::wstring &name); // [ListCtrl.md#selection-restored]
  void fill_context_menu(wxMenu &menu,
                         bool on_row) const; // [ListCtrl.md#context-menu]
  void on_dropped(const std::wstring &path); // [ListCtrl.md#drop]
  void update();
  void refresh_status(); // [ListCtrl.md#refresh_status]
  static constexpr int NAME_COLUMN = 0;
  static constexpr int STATUS_COLUMN = 1;
  static constexpr int SIDES_COLUMN = 2; // [ListCtrl.md#sides]
private:
  bool show_status(long row);
  void fit_columns(); // [ListCtrl.md#fit_columns]
  int fitting_width(int column, int minimum) const;
  long right_clicked_ = wxNOT_FOUND; // [ListCtrl.md#right-click]
  bool filling_ = false;             // [ListCtrl.md#checkbox]
  LocalPresence presence_;           // [ListCtrl.md#sides]
  wxString sides(const AFS_Core::SyncItem &item) const;
  wxString side(const std::wstring &path, bool source) const;
  void on_item_checked(wxListEvent &); // [ListCtrl.md#checkbox]
  void on_key_down(wxListEvent &);     // [ListCtrl.md#keys]
  void on_open_folder(wxCommandEvent &);
  void on_move(wxCommandEvent &);     // [ListCtrl.md#order]
  void on_raw_key_down(wxKeyEvent &); // [ListCtrl.md#keys]
  bool toggle_focused_check();        // [ListCtrl.md#checkbox]
  void move_selected(int steps);
  void on_item_activated(wxListEvent &);   // [ListCtrl.md#activated]
  void on_item_right_click(wxListEvent &); // [ListCtrl.md#right-click]
  void on_context_menu(wxContextMenuEvent &);
  wxDECLARE_EVENT_TABLE();
};

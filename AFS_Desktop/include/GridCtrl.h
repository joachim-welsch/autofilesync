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
#include "wx/grid.h"

#include <array>
#include <string>
#include <vector>
#include <cstdint>
#include <chrono>
#include <set>
#include <memory>
#include <optional>
#include <functional>
import afs_desktop.local_presence;
import afs_core.sync_item;

namespace grid_column { // [GridCtrl.md#columns]
constexpr int NAME = 0;
constexpr int ACTIVE = 1;
constexpr int TYPE = 2;
constexpr int MODE = 3;
constexpr int SOURCE = 4;
constexpr int TARGET = 5;
constexpr int STATUS = 6;
constexpr int COUNT = 7;
} // namespace grid_column

class GridCtrl : public wxGrid {
public:
  GridCtrl(wxWindow *parent, const wxWindowID id, const wxPoint &pos,
           const wxSize &size);

  void add_data_items();
  std::wstring get_selected() const;
  std::vector<std::wstring>
  selected_names() const; // [GridCtrl.md#several-rows]
  std::wstring name_of(int row) const;
  void select(const std::wstring &name); // [GridCtrl.md#selection-restored]
  void select(const std::vector<std::wstring> &names,
              const std::wstring &cursor);
  void update();
  void refresh_status(); // [GridCtrl.md#status-column]
  void adjust_column_widths(int window_width);
  void sort_by(int column);          // [GridCtrl.md#sorting]
  void filter(const wxString &text); // [GridCtrl.md#filter]
  void fill_context_menu(wxMenu &menu,
                         bool on_row) const; // [GridCtrl.md#context-menu]
  wxString shown(int row, int column) const; // [GridCtrl.md#missing]
  void on_dropped(const std::wstring &path); // [GridCtrl.md#drop]
private:
  LocalPresence presence_; // [GridCtrl.md#missing]
  void show_presence(int row);
  bool missing(int row, int column) const;
  void on_key_down(wxKeyEvent &); // [GridCtrl.md#keys]
  void on_context_menu(wxContextMenuEvent &);
  void on_open_folder(wxCommandEvent &);
  int sort_column_ = wxNOT_FOUND; // [GridCtrl.md#sorting]
  bool ascending_ = true;
  wxString filter_; // [GridCtrl.md#filter]
  std::array<int, grid_column::COUNT>
      user_widths_{}; // [GridCtrl.md#remembered]
  void restore_layout();
  void remember_sorting() const;
  void on_column_sized(wxGridSizeEvent &);
  void on_label_right_click(wxGridEvent &);
  void on_reset_column_widths(wxCommandEvent &);
  std::vector<AFS_Core::SyncItem> shown_items() const;
  void show_column_labels();
  void on_label_click(wxGridEvent &);
  void add_row(int row, const AFS_Core::SyncItem &item);
  void show_path(int row, int column,
                 const std::wstring &path); // [GridCtrl.md#device-path]
  void show_status(int row);
  void select_row(const wxGridEvent &event);
  void on_cell_value_changed(wxGridEvent &);
  void on_double_click(wxGridEvent &); // [GridCtrl.md#double-click]
  void on_right_click(wxGridEvent &);  // [GridCtrl.md#right-click]
  wxDECLARE_EVENT_TABLE();
};

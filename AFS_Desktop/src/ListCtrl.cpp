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
#include "ListCtrl.h"
#include <algorithm>
#include <filesystem>
#include "ItemStatusView.h"
#include "PhoneDirDialog.h"
#include <wx/dnd.h>
#include <functional>
#include <string>
#include <cstdint>
#include <chrono>
#include <set>
#include <vector>
#include <memory>
#include <optional>
#include <wx/menu.h>
#include <UtilitiesConfig.h>
import afs_desktop.view_commands;
import afs_desktop.auto_save;
import afs_desktop.id;
import afs_desktop.utilwx;
import afs_core.config;
import utilities.translation;

using namespace AFS_Core;

using std::wstring;
using utilwx::tul;

wxBEGIN_EVENT_TABLE(ListCtrl, wxListCtrl)
    EVT_LIST_ITEM_ACTIVATED(wxID_ANY, ListCtrl::on_item_activated)
        EVT_LIST_ITEM_RIGHT_CLICK(wxID_ANY, ListCtrl::on_item_right_click)
            EVT_LIST_KEY_DOWN(wxID_ANY, ListCtrl::on_key_down)
                EVT_KEY_DOWN(ListCtrl::on_raw_key_down)
                    EVT_LIST_ITEM_CHECKED(wxID_ANY, ListCtrl::on_item_checked)
                        EVT_LIST_ITEM_UNCHECKED(wxID_ANY,
                                                ListCtrl::on_item_checked)
                            EVT_CONTEXT_MENU(ListCtrl::on_context_menu)
                                EVT_MENU(tul(id::OpenSourceFolder),
                                         ListCtrl::on_open_folder)
                                    EVT_MENU(tul(id::OpenTargetFolder),
                                             ListCtrl::on_open_folder)
                                        EVT_MENU(tul(id::MoveSyncUp),
                                                 ListCtrl::on_move)
                                            EVT_MENU(tul(id::MoveSyncDown),
                                                     ListCtrl::on_move)
                                                wxEND_EVENT_TABLE()

                                                    namespace
{
  constexpr int MIN_NAME_WIDTH = 150;
  constexpr int MIN_STATUS_WIDTH = 200;
  constexpr int MIN_SIDES_WIDTH = 200;
  const wxString SIDES_ARROW = L" \u2192 ";
  const wxString MISSING_SYMBOL = L"\u26A0 "; // [ListCtrl.md#sides]
  constexpr int CELL_PADDING = 24;            // [ListCtrl.md#fit_columns]
}

ListCtrl::ListCtrl(wxWindow *parent, const wxWindowID id, const wxPoint &pos,
                   const wxSize &size, long style)
    : wxListCtrl(parent, id, pos, size, style)
{
  InsertColumn(NAME_COLUMN, translation::translate("name"));
  InsertColumn(STATUS_COLUMN, translation::translate("column_status"));
  InsertColumn(SIDES_COLUMN, translation::translate("column_sides"));
  EnableCheckBoxes(); // [ListCtrl.md#checkbox]
  SetDropTarget(new view_commands::PathDropTarget(
      [this](const wstring &path) { on_dropped(path); }));
}

void ListCtrl::add_data_items()
{
  const auto configured = Config::instance().syncitems();
  const std::vector<SyncItem> items(configured.begin(), configured.end());
  filling_ = true;
  long row = 0;
  for (const SyncItem &item : items) {
    InsertItem(row, item.name());
    CheckItem(row++, item.enabled());
  }
  filling_ = false;
  presence_.watch(items);
  refresh_status();
}

bool ListCtrl::show_status(long row)
{
  const std::optional<SyncItem> item =
      Config::instance().find_by_name(GetItemText(row).ToStdWstring());
  if (!item)
    return false;
  const item_status_view::Cell cell = item_status_view::cell(*item);
  const wxString status = item_status_view::symbol(*item) + L" " + cell.text;
  const wxString shown_sides = sides(*item);
  if (GetItemText(row, STATUS_COLUMN) == status &&
      GetItemText(row, SIDES_COLUMN) ==
          shown_sides) // [ListCtrl.md#refresh_status]
    return false;
  SetItem(row, STATUS_COLUMN, status);
  SetItem(row, SIDES_COLUMN, shown_sides);
  SetItemTextColour(row, cell.colour.value_or(GetTextColour()));
  return true;
}

void ListCtrl::refresh_status() // [ListCtrl.md#refresh_status]
{
  bool changed = false;
  for (long row = 0; row < GetItemCount(); ++row)
    changed = show_status(row) || changed;
  if (changed)
    fit_columns(); // [ListCtrl.md#fit_columns]
}

int ListCtrl::fitting_width(int column,
                            int minimum) const // [ListCtrl.md#fit_columns]
{
  int width = FromDIP(minimum);
  for (long row = 0; row < GetItemCount(); ++row)
    width = std::max(width, GetTextExtent(GetItemText(row, column)).x +
                                FromDIP(CELL_PADDING));
  return width;
}

void ListCtrl::fit_columns() // [ListCtrl.md#fit_columns]
{
  SetColumnWidth(NAME_COLUMN, fitting_width(NAME_COLUMN, MIN_NAME_WIDTH));
  SetColumnWidth(STATUS_COLUMN, fitting_width(STATUS_COLUMN, MIN_STATUS_WIDTH));
  SetColumnWidth(SIDES_COLUMN, fitting_width(SIDES_COLUMN, MIN_SIDES_WIDTH));
  for (wxWindow *part : GetChildren()) // [ListCtrl.md#header-repaint]
    part->Refresh();
}

wxString ListCtrl::side(const wstring &path,
                        bool source) const // [ListCtrl.md#sides]
{
  const wxString shown = display_path(path); // [PhoneDirDialog.md#display_path]
  const wxString name = std::filesystem::path(path).filename().wstring();
  const wxString brief =
      LocalPresence::remote(path) || name.empty() ? shown : name;
  return presence_.missing(path, source)
             ? MISSING_SYMBOL + brief + L" (" +
                   translation::translate("tree_missing") + L")"
             : brief;
}

wxString ListCtrl::sides(const SyncItem &item) const
{
  return side(item.source(), true) + SIDES_ARROW + side(item.target(), false);
}

void ListCtrl::on_item_checked(wxListEvent &event) // [ListCtrl.md#checkbox]
{
  if (filling_)
    return;
  const long row = event.GetIndex();
  auto item = Config::instance().find_by_name(GetItemText(row).ToStdWstring());
  if (!item || item->enabled() == IsItemChecked(row))
    return;
  item->enabled(IsItemChecked(row));
  Config::instance().update_by_name(item->name(), *item);
  autosave::after_change(this); // [AutoSave.md#after_change]
  refresh_status();
}

wstring ListCtrl::get_selected() const
{
  const long sel = GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
  if (sel != wxNOT_FOUND) {
    return GetItemText(sel).ToStdWstring();
  } else
    return L"";
}

void ListCtrl::select(const wstring &name)
{
  for (long row = 0; row < GetItemCount(); ++row) {
    if (GetItemText(row).ToStdWstring() != name)
      continue;
    SetItemState(row, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                 wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
    EnsureVisible(row);
    return;
  }
}

void ListCtrl::update()
{
  const wstring selected_name =
      get_selected(); // [ListCtrl.md#selection-restored]
  DeleteAllItems();   // [ListCtrl.md#items-only]
  add_data_items();
  if (!selected_name.empty())
    select(selected_name);
}

void ListCtrl::on_item_activated(wxListEvent &) // [ListCtrl.md#activated]
{
  view_commands::request(*this, tul(id::EditSync));
}

void ListCtrl::on_key_down(wxListEvent &event) // [ListCtrl.md#keys]
{
  const int key = event.GetKeyCode();
  if ((key == WXK_DELETE || key == WXK_NUMPAD_DELETE) &&
      !get_selected().empty())
    view_commands::request(*this, tul(id::DeleteSync));
  else
    event.Skip();
}

bool ListCtrl::toggle_focused_check() // [ListCtrl.md#checkbox]
{
  const long row = GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_FOCUSED);
  if (row < 0)
    return false;
  CheckItem(row, !IsItemChecked(row));
  return true;
}

void ListCtrl::on_dropped(const wstring &path) // [ListCtrl.md#drop]
{
  view_commands::request_new_sync(*this, path, true);
}

void ListCtrl::on_raw_key_down(wxKeyEvent &event) // [ListCtrl.md#keys]
{
  const int key = event.GetKeyCode();
  if (event.GetModifiers() == wxMOD_CONTROL &&
      (key == WXK_UP || key == WXK_DOWN))
    move_selected(key == WXK_UP ? -1 : 1);
  else if (event.GetModifiers() != wxMOD_NONE || key != WXK_SPACE ||
           !toggle_focused_check()) // [ListCtrl.md#checkbox]
    event.Skip();
}

void ListCtrl::move_selected(int steps) // [ListCtrl.md#order]
{
  if (!Config::instance().move_by_name(get_selected(), steps))
    return;
  autosave::after_change(this); // [AutoSave.md#after_change]
  update();
}

void ListCtrl::on_move(wxCommandEvent &event)
{
  move_selected(event.GetId() == tul(id::MoveSyncUp) ? -1 : 1);
}

void ListCtrl::on_open_folder(wxCommandEvent &event)
{
  if (const auto item = Config::instance().find_by_name(get_selected()))
    view_commands::open_folder(*this, *item, event.GetId());
}

void ListCtrl::on_item_right_click(
    wxListEvent &event) // [ListCtrl.md#right-click]
{
  right_clicked_ = event.GetIndex();
  select(GetItemText(right_clicked_).ToStdWstring());
  event.Skip();
}

void ListCtrl::fill_context_menu(
    wxMenu &menu, bool on_row) const // [ListCtrl.md#context-menu]
{
  const auto item =
      on_row ? Config::instance().find_by_name(get_selected()) : std::nullopt;
  if (!item) {
    menu.Append(tul(id::File_new_Synchronization),
                translation::translate("menu_new_synchronisation"));
    return;
  }
  view_commands::fill_item_menu(menu, *item, true);
  const long row = GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
  menu.AppendSeparator();
  menu.Append(tul(id::MoveSyncUp), translation::translate("context_move_up"))
      ->Enable(row > 0); // [ListCtrl.md#order]
  menu.Append(tul(id::MoveSyncDown),
              translation::translate("context_move_down"))
      ->Enable(row + 1 < GetItemCount());
}

void ListCtrl::on_context_menu(
    wxContextMenuEvent &event) // [ListCtrl.md#context-menu]
{
  const bool from_keyboard = event.GetPosition() == wxDefaultPosition;
  const bool on_row = from_keyboard || right_clicked_ != wxNOT_FOUND;
  right_clicked_ = wxNOT_FOUND;
  if (!on_row)
    for (long row = 0; row < GetItemCount(); ++row)
      SetItemState(row, 0, wxLIST_STATE_SELECTED);
  wxMenu menu;
  fill_context_menu(menu, on_row);
  PopupMenu(&menu);
}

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
#include "GridCtrl.h"
#include "PhoneDirDialog.h"

#include "AutoSave.h"
#include "Config.h"
#include "id.h"
#include "ItemStatusView.h"
#include "TextResources.h"
#include "Translation.h"
#include "utilwx.h"

using namespace AFS_Core;
using namespace grid_column;

using std::wstring;
using utilwx::tul;

namespace {
constexpr int MIN_NAME_WIDTH = 150;  // [GridCtrl.md#MIN_NAME_WIDTH]
constexpr int ACTIVE_WIDTH = 50;
constexpr int SHARED_COLUMNS = 3;
constexpr int WINDOW_MARGIN = 20;
constexpr int MIN_SHARED_WIDTH = 100;
}

wxBEGIN_EVENT_TABLE(GridCtrl, wxGrid)
EVT_GRID_CELL_LEFT_DCLICK(GridCtrl::on_double_click)
EVT_GRID_CELL_RIGHT_CLICK(GridCtrl::on_right_click)
EVT_GRID_CELL_CHANGED(GridCtrl::on_cell_value_changed)
wxEND_EVENT_TABLE()

GridCtrl::GridCtrl(wxWindow* parent, const wxWindowID id, const wxPoint& pos, const wxSize& size)
    : wxGrid(parent, id, pos, size)
{
    CreateGrid(0, COUNT, wxGridSelectRows);
    HideRowLabels();  // [GridCtrl.md#columns]
    SetColLabelValue(NAME, translation::translate("name"));
    SetColLabelValue(ACTIVE, translation::translate("active"));
    SetColLabelValue(SOURCE, translation::translate("source"));
    SetColLabelValue(TARGET, translation::translate("target"));
    SetColLabelValue(STATUS, translation::translate("column_status"));
    SetColLabelSize(FromDIP(25));
    SetColSize(ACTIVE, FromDIP(ACTIVE_WIDTH));
}

void GridCtrl::show_path(int row, int column, const wstring& path)
{
    const wxString shown = display_path(path);  // [PhoneDirDialog.md#display_path]
    SetCellValue(row, column, shown);
    SetReadOnly(row, column, shown != wxString(path));  // [GridCtrl.md#device-path]
}

void GridCtrl::add_row(int row, const SyncItem& item)
{
    SetCellValue(row, NAME, item.name());
    SetReadOnly(row, NAME);
    SetCellRenderer(row, ACTIVE, new wxGridCellBoolRenderer);
    SetCellEditor(row, ACTIVE, new wxGridCellBoolEditor);
    SetCellValue(row, ACTIVE, item.enabled() ? L"1" : L"");
    show_path(row, SOURCE, item.source());
    show_path(row, TARGET, item.target());
    SetReadOnly(row, STATUS);
    show_status(row);
}

void GridCtrl::add_data_items()
{
    const auto items = Config::instance().syncitems();
    AppendRows(static_cast<int>(items.size()));
    int row = 0;
    for (const auto& item : items)
        add_row(row++, item);
    AutoSizeColumn(NAME, false);  // [GridCtrl.md#MIN_NAME_WIDTH]
    if (GetColSize(NAME) < FromDIP(MIN_NAME_WIDTH))
        SetColSize(NAME, FromDIP(MIN_NAME_WIDTH));
    adjust_column_widths(GetSize().GetWidth());
}

wstring GridCtrl::name_of(int row) const
{
    return row < 0 || row >= GetNumberRows() ? wstring() : GetCellValue(row, NAME).ToStdWstring();
}

wstring GridCtrl::get_selected() const
{
    return name_of(GetGridCursorRow());
}

void GridCtrl::select(const wstring& name)
{
    for (int row = 0; row < GetNumberRows(); ++row) {
        if (name_of(row) != name)
            continue;
        SetGridCursor(row, NAME);
        SelectRow(row);
        return;
    }
}

void GridCtrl::update()
{
    const wstring selected_name = get_selected();  // [GridCtrl.md#selection-restored]
    if (GetNumberRows() > 0)
        DeleteRows(0, GetNumberRows());
    add_data_items();
    if (!selected_name.empty())
        select(selected_name);
}

void GridCtrl::show_status(int row)
{
    const std::optional<SyncItem> item = Config::instance().find_by_name(name_of(row));
    if (!item)
        return;
    const item_status_view::Cell cell = item_status_view::cell(*item);
    if (GetCellValue(row, STATUS) == cell.text)
        return;
    SetCellValue(row, STATUS, cell.text);
    SetCellTextColour(row, STATUS, cell.colour.value_or(GetDefaultCellTextColour()));
}

void GridCtrl::refresh_status()  // [GridCtrl.md#status-column]
{
    for (int row = 0; row < GetNumberRows(); ++row)
        show_status(row);
}

void GridCtrl::select_row(const wxGridEvent& event)
{
    SetGridCursor(event.GetRow(), event.GetCol());
    SelectRow(event.GetRow());
}

void GridCtrl::on_double_click(wxGridEvent& event)  // [GridCtrl.md#double-click]
{
    if (!IsReadOnly(event.GetRow(), event.GetCol())) {
        event.Skip();
        return;
    }
    select_row(event);
    wxQueueEvent(wxGetTopLevelParent(this), new wxCommandEvent(wxEVT_MENU, tul(id::EditSync)));
}

void GridCtrl::on_right_click(wxGridEvent& event)  // [GridCtrl.md#right-click]
{
    select_row(event);
    event.Skip();
}

void GridCtrl::on_cell_value_changed(wxGridEvent& event)
{
    const int row = event.GetRow(), column = event.GetCol();
    const wxString value = GetCellValue(row, column);
    auto found = Config::instance().find_by_name(name_of(row));
    event.Skip();
    if (!found)
        return;
    if ((column == SOURCE || column == TARGET) && value.IsEmpty()) {  // [GridCtrl.md#empty-source-or-target-rejected]
        wxMessageBox(translation::translate("source_target_required"), translation::translate("error"), wxOK | wxICON_WARNING, this);
        show_path(row, column, column == SOURCE ? found->source() : found->target());
        return;
    }
    switch (column) {
    case ACTIVE: found->enabled(value == L"1"); break;
    case SOURCE: found->source(value.ToStdWstring()); break;
    case TARGET: found->target(value.ToStdWstring()); break;
    default: return;
    }
    Config::instance().update_by_name(found->name(), *found);  // [GridCtrl.md#copy-written-back]
    autosave::after_change(this);
}

void GridCtrl::adjust_column_widths(int window_width)
{
    const int shared = window_width - GetColSize(NAME) - FromDIP(ACTIVE_WIDTH) - WINDOW_MARGIN;
    if (shared < MIN_SHARED_WIDTH)
        return;
    for (const int column : {SOURCE, TARGET, STATUS})
        SetColSize(column, shared / SHARED_COLUMNS);
}

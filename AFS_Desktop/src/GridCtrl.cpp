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
#include "ItemStatus.h"
#include "ItemStatusView.h"
#include "TextResources.h"
#include "Translation.h"
#include "utilwx.h"
#include <wx/config.h>
#include <wx/dnd.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <iterator>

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
constexpr std::array<const char*, COUNT> COLUMN_TITLES{"name", "active", "type", "column_mode", "source", "target", "column_status"};
const wxString ASCENDING_MARK = L" \u25B2";  // [GridCtrl.md#sorting]
const wxString DESCENDING_MARK = L" \u25BC";
const wxString SORT_COLUMN_KEY = "/Grid/sort_column";  // [GridCtrl.md#remembered]
const wxString SORT_ASCENDING_KEY = "/Grid/sort_ascending";
const wxString MISSING_SYMBOL = L"\u26A0 ";  // [GridCtrl.md#missing]

wxString width_key(int column)
{
    return wxString::Format("/Grid/width_%d", column);
}

wxString mode(const SyncItem& item)
{
    return translation::translate(item.del_aftercopy() ? "mode_move_short" : item.two_way_sync() ? "mode_two_way_short" : "mode_backup_short");
}

int urgency(const SyncItem& item)  // [GridCtrl.md#sorting]
{
    return -static_cast<int>(item_status::kind(item, item_status::of(item)));
}

wxString text_of(const SyncItem& item, int column)
{
    switch (column) {
    case TYPE: return sync_item_type_to_str(item.sync_item_type());
    case MODE: return mode(item);
    case SOURCE: return display_path(item.source());
    case TARGET: return display_path(item.target());
    default: return item.name();
    }
}

wstring folder(const SyncItem& item, bool source)
{
    const std::filesystem::path path = source ? item.source() : item.target();
    return item.sync_item_type() == SyncItemType::File ? path.parent_path().wstring() : path.wstring();
}

class PathRenderer: public wxGridCellStringRenderer {  // [GridCtrl.md#missing]
public:
    void Draw(wxGrid& grid, wxGridCellAttr& attr, wxDC& dc, const wxRect& rect, int row, int column, bool selected) override
    {
        wxGridCellRenderer::Draw(grid, attr, dc, rect, row, column, selected);
        SetTextColoursAndFont(grid, attr, dc, selected);
        wxRect inner = rect;
        inner.Inflate(-1);
        grid.DrawTextRectangle(dc, static_cast<const GridCtrl&>(grid).shown(row, column), inner, attr);
    }
    wxGridCellRenderer* Clone() const override { return new PathRenderer; }
};

bool matches(const SyncItem& item, const wxString& lowered_filter)  // [GridCtrl.md#filter]
{
    if (lowered_filter.empty())
        return true;
    for (const int column : {NAME, TYPE, MODE, SOURCE, TARGET})
        if (text_of(item, column).Lower().Contains(lowered_filter))
            return true;
    return item_status_view::cell(item).text.Lower().Contains(lowered_filter);
}

class DropTarget: public wxFileDropTarget {  // [GridCtrl.md#drop]
    GridCtrl& grid_;
public:
    explicit DropTarget(GridCtrl& grid): grid_(grid) {}
    bool OnDropFiles(wxCoord, wxCoord, const wxArrayString& dropped) override
    {
        if (dropped.empty())
            return false;
        grid_.on_dropped(dropped.front().ToStdWstring());
        return true;
    }
};

bool before(const SyncItem& left, const SyncItem& right, int column)
{
    if (column == ACTIVE)
        return left.enabled() && !right.enabled();
    if (column == STATUS)
        return urgency(left) < urgency(right);
    return text_of(left, column).CmpNoCase(text_of(right, column)) < 0;
}
}

wxBEGIN_EVENT_TABLE(GridCtrl, wxGrid)
EVT_GRID_LABEL_LEFT_CLICK(GridCtrl::on_label_click)
EVT_GRID_LABEL_LEFT_DCLICK(GridCtrl::on_label_click)  // [GridCtrl.md#sorting]
EVT_GRID_CELL_LEFT_DCLICK(GridCtrl::on_double_click)
EVT_GRID_CELL_RIGHT_CLICK(GridCtrl::on_right_click)
EVT_GRID_CELL_CHANGED(GridCtrl::on_cell_value_changed)
EVT_GRID_COL_SIZE(GridCtrl::on_column_sized)
EVT_GRID_LABEL_RIGHT_CLICK(GridCtrl::on_label_right_click)
EVT_MENU(tul(id::ResetColumnWidths), GridCtrl::on_reset_column_widths)
EVT_KEY_DOWN(GridCtrl::on_key_down)
EVT_CONTEXT_MENU(GridCtrl::on_context_menu)
EVT_MENU(tul(id::OpenSourceFolder), GridCtrl::on_open_folder)
EVT_MENU(tul(id::OpenTargetFolder), GridCtrl::on_open_folder)
wxEND_EVENT_TABLE()

GridCtrl::GridCtrl(wxWindow* parent, const wxWindowID id, const wxPoint& pos, const wxSize& size)
    : wxGrid(parent, id, pos, size)
{
    CreateGrid(0, COUNT, wxGridSelectRows);
    HideRowLabels();  // [GridCtrl.md#columns]
    restore_layout();
    show_column_labels();
    SetColLabelSize(FromDIP(25));
    SetColSize(ACTIVE, FromDIP(ACTIVE_WIDTH));
    GetGridWindow()->SetDropTarget(new DropTarget(*this));
}

void GridCtrl::restore_layout()  // [GridCtrl.md#remembered]
{
    const wxConfigBase* const config = wxConfig::Get();
    const long column = config->ReadLong(SORT_COLUMN_KEY, wxNOT_FOUND);
    sort_column_ = column >= 0 && column < COUNT ? static_cast<int>(column) : wxNOT_FOUND;
    ascending_ = config->ReadBool(SORT_ASCENDING_KEY, true);
    for (int i = 0; i < COUNT; ++i)
        user_widths_[static_cast<size_t>(i)] = std::max(0, static_cast<int>(config->ReadLong(width_key(i), 0)));
}

void GridCtrl::remember_sorting() const
{
    wxConfigBase* const config = wxConfig::Get();
    config->Write(SORT_COLUMN_KEY, static_cast<long>(sort_column_));
    config->Write(SORT_ASCENDING_KEY, ascending_);
    config->Flush();
}

void GridCtrl::on_column_sized(wxGridSizeEvent& event)  // [GridCtrl.md#remembered]
{
    const int column = event.GetRowOrCol();
    event.Skip();
    if (column < 0 || column >= COUNT)
        return;
    user_widths_[static_cast<size_t>(column)] = ToDIP(GetColSize(column));
    wxConfig::Get()->Write(width_key(column), static_cast<long>(user_widths_[static_cast<size_t>(column)]));
    wxConfig::Get()->Flush();
}

void GridCtrl::on_label_right_click(wxGridEvent&)
{
    wxMenu menu;
    menu.Append(tul(id::ResetColumnWidths), translation::translate("grid_reset_column_widths"));
    PopupMenu(&menu);
}

void GridCtrl::on_reset_column_widths(wxCommandEvent&)  // [GridCtrl.md#remembered]
{
    user_widths_.fill(0);
    for (int i = 0; i < COUNT; ++i)
        wxConfig::Get()->DeleteEntry(width_key(i));
    wxConfig::Get()->Flush();
    update();
}

void GridCtrl::on_dropped(const wstring& path)  // [GridCtrl.md#drop]
{
    constexpr int AS_SOURCE = 1;
    auto* const request = new wxCommandEvent(wxEVT_MENU, tul(id::NewSyncHere));
    request->SetString(path);
    request->SetInt(AS_SOURCE);
    wxQueueEvent(wxGetTopLevelParent(this), request);
}

void GridCtrl::show_column_labels()
{
    for (int column = 0; column < COUNT; ++column) {
        const wxString mark = column != sort_column_ ? wxString() : ascending_ ? ASCENDING_MARK : DESCENDING_MARK;
        SetColLabelValue(column, translation::translate(COLUMN_TITLES[static_cast<size_t>(column)]) + mark);
    }
}

std::vector<SyncItem> GridCtrl::shown_items() const  // [GridCtrl.md#sorting]
{
    const auto configured = Config::instance().syncitems();
    std::vector<SyncItem> items;
    std::ranges::copy_if(configured, std::back_inserter(items), [lowered = filter_.Lower()](const SyncItem& item) { return matches(item, lowered); });
    if (sort_column_ != wxNOT_FOUND)
        std::ranges::stable_sort(items, [this](const SyncItem& left, const SyncItem& right) { return ascending_ ? before(left, right, sort_column_) : before(right, left, sort_column_); });
    return items;
}

void GridCtrl::sort_by(int column)  // [GridCtrl.md#sorting]
{
    if (column != sort_column_) {
        sort_column_ = column;
        ascending_ = true;
    }
    else if (ascending_)
        ascending_ = false;
    else
        sort_column_ = wxNOT_FOUND;
    remember_sorting();
    show_column_labels();
    update();
}

void GridCtrl::filter(const wxString& text)  // [GridCtrl.md#filter]
{
    if (text == filter_)
        return;
    filter_ = text;
    update();
}

void GridCtrl::on_label_click(wxGridEvent& event)
{
    if (event.GetCol() >= 0)
        sort_by(event.GetCol());
}

void GridCtrl::show_path(int row, int column, const wstring& path)
{
    const wxString shown = display_path(path);  // [PhoneDirDialog.md#display_path]
    SetCellValue(row, column, shown);
    SetCellRenderer(row, column, new PathRenderer);
    SetReadOnly(row, column, shown != wxString(path));  // [GridCtrl.md#device-path]
}

void GridCtrl::watch_local_paths(const std::vector<SyncItem>& items)
{
    std::vector<wstring> sources, targets;
    for (const SyncItem& item : items) {
        if (!LocalPresence::remote(item.source()))
            sources.push_back(item.source());
        if (!LocalPresence::remote(item.target()))
            targets.push_back(item.target());
    }
    presence_.watch(std::move(sources), std::move(targets));
}

bool GridCtrl::missing(int row, int column) const
{
    const bool source = column == SOURCE;
    if (!source && column != TARGET)
        return false;
    const auto item = Config::instance().find_by_name(name_of(row));
    return item && presence_.missing(source ? item->source() : item->target(), source);
}

wxString GridCtrl::shown(int row, int column) const  // [GridCtrl.md#missing]
{
    const wxString value = GetCellValue(row, column);
    return missing(row, column) ? MISSING_SYMBOL + value + L" (" + translation::translate("tree_missing") + L")" : value;
}

void GridCtrl::show_presence(int row)
{
    for (const int column : {SOURCE, TARGET}) {
        const wxColour colour = missing(row, column) ? item_status_view::problem_colour() : GetDefaultCellTextColour();
        if (GetCellTextColour(row, column) == colour)
            continue;
        SetCellTextColour(row, column, colour);
        RefreshBlock(row, column, row, column);
    }
}

void GridCtrl::add_row(int row, const SyncItem& item)
{
    SetCellValue(row, NAME, item.name());
    SetReadOnly(row, NAME);
    SetCellRenderer(row, ACTIVE, new wxGridCellBoolRenderer);
    SetCellEditor(row, ACTIVE, new wxGridCellBoolEditor);
    SetCellValue(row, ACTIVE, item.enabled() ? L"1" : L"");
    for (const int column : {TYPE, MODE}) {
        SetCellValue(row, column, text_of(item, column));
        SetReadOnly(row, column);
    }
    show_path(row, SOURCE, item.source());
    show_path(row, TARGET, item.target());
    SetReadOnly(row, STATUS);
    show_status(row);
}

void GridCtrl::add_data_items()
{
    const auto items = shown_items();
    AppendRows(static_cast<int>(items.size()));
    int row = 0;
    for (const auto& item : items)
        add_row(row++, item);
    watch_local_paths(items);
    for (const int column : {NAME, TYPE, MODE})
        AutoSizeColumn(column, false);  // [GridCtrl.md#MIN_NAME_WIDTH]
    if (GetColSize(NAME) < FromDIP(MIN_NAME_WIDTH))
        SetColSize(NAME, FromDIP(MIN_NAME_WIDTH));
    SetColSize(ACTIVE, FromDIP(ACTIVE_WIDTH));
    for (int column = 0; column < COUNT; ++column)
        if (const int width = user_widths_[static_cast<size_t>(column)]; width > 0)
            SetColSize(column, FromDIP(width));  // [GridCtrl.md#remembered]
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

std::vector<wstring> GridCtrl::selected_names() const  // [GridCtrl.md#several-rows]
{
    std::vector<wstring> names;
    for (const wxGridBlockCoords& block : GetSelectedRowBlocks())
        for (int row = block.GetTopRow(); row <= block.GetBottomRow(); ++row)
            names.push_back(name_of(row));
    if (names.empty() && !get_selected().empty())
        names.push_back(get_selected());
    return names;
}

void GridCtrl::select(const wstring& name)
{
    select({name}, name);
}

void GridCtrl::select(const std::vector<wstring>& names, const wstring& cursor)
{
    for (int row = 0; row < GetNumberRows(); ++row)
        if (name_of(row) == cursor)
            SetGridCursor(row, std::max(GetGridCursorCol(), NAME));
    ClearSelection();
    for (int row = 0; row < GetNumberRows(); ++row)
        if (std::ranges::find(names, name_of(row)) != names.end())
            SelectRow(row, true);
}

void GridCtrl::update()
{
    const std::vector<wstring> names = selected_names();  // [GridCtrl.md#selection-restored]
    const wstring cursor = get_selected();
    if (GetNumberRows() > 0)
        DeleteRows(0, GetNumberRows());
    add_data_items();
    select(names, cursor);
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
    for (int row = 0; row < GetNumberRows(); ++row) {
        show_status(row);
        show_presence(row);
    }
}

void GridCtrl::request(int command)
{
    wxQueueEvent(wxGetTopLevelParent(this), new wxCommandEvent(wxEVT_MENU, command));
}

void GridCtrl::on_key_down(wxKeyEvent& event)  // [GridCtrl.md#keys]
{
    const int key = event.GetKeyCode();
    const bool enter = key == WXK_RETURN || key == WXK_NUMPAD_ENTER, del = key == WXK_DELETE || key == WXK_NUMPAD_DELETE;
    if ((!enter && !del) || IsCellEditControlShown() || event.HasAnyModifiers() || get_selected().empty()) {
        event.Skip();
        return;
    }
    select(selected_names(), get_selected());
    request(tul(enter ? id::EditSync : id::DeleteSync));
}

void GridCtrl::fill_context_menu(wxMenu& menu, bool on_row) const  // [GridCtrl.md#context-menu]
{
    const auto item = on_row ? Config::instance().find_by_name(get_selected()) : std::nullopt;
    if (!item) {
        menu.Append(tul(id::File_new_Synchronization), translation::translate("menu_new_synchronisation"));
        return;
    }
    const bool one = selected_names().size() == 1;  // [GridCtrl.md#several-rows]
    menu.Append(tul(id::EditSync), translation::translate("context_edit"))->Enable(one);
    menu.AppendCheckItem(tul(id::ToggleSyncEnabled), translation::translate("context_active"))->Check(item->enabled());
    menu.Append(tul(id::OpenSourceFolder), translation::translate("context_open_source"))->Enable(one && !LocalPresence::remote(item->source()));
    menu.Append(tul(id::OpenTargetFolder), translation::translate("context_open_target"))->Enable(one && !LocalPresence::remote(item->target()));
    menu.AppendSeparator();
    menu.Append(tul(id::DeleteSync), translation::translate("context_delete"));
}

void GridCtrl::on_context_menu(wxContextMenuEvent& event)  // [GridCtrl.md#context-menu]
{
    bool on_row = !get_selected().empty();
    if (event.GetPosition() != wxDefaultPosition) {
        const wxPoint point = CalcUnscrolledPosition(GetGridWindow()->ScreenToClient(event.GetPosition()));
        const int row = YToRow(point.y);
        on_row = row != wxNOT_FOUND;
        if (on_row && row != GetGridCursorRow())
            select_row(wxGridEvent(GetId(), wxEVT_GRID_CELL_RIGHT_CLICK, this, row, NAME));
    }
    wxMenu menu;
    fill_context_menu(menu, on_row);
    PopupMenu(&menu);
}

void GridCtrl::on_open_folder(wxCommandEvent& event)
{
    if (const auto item = Config::instance().find_by_name(get_selected()))
        utilwx::open_folder(this, folder(*item, event.GetId() == tul(id::OpenSourceFolder)));
}

void GridCtrl::select_row(const wxGridEvent& event)  // [GridCtrl.md#several-rows]
{
    const wstring clicked = name_of(event.GetRow());
    std::vector<wstring> names = selected_names();
    if (std::ranges::find(names, clicked) == names.end())
        names = {clicked};
    SetGridCursor(event.GetRow(), event.GetCol());
    select(names, clicked);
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

void GridCtrl::adjust_column_widths(int window_width)  // [GridCtrl.md#remembered]
{
    int shared = window_width - WINDOW_MARGIN, sharing = 0;
    for (int column = 0; column < COUNT; ++column) {
        const bool shares = (column == SOURCE || column == TARGET || column == STATUS) && user_widths_[static_cast<size_t>(column)] == 0;
        sharing += shares;
        shared -= shares ? 0 : GetColSize(column);
    }
    if (sharing == 0 || shared / sharing < MIN_SHARED_WIDTH / SHARED_COLUMNS)
        return;
    for (const int column : {SOURCE, TARGET, STATUS})
        if (user_widths_[static_cast<size_t>(column)] == 0)
            SetColSize(column, shared / sharing);
}

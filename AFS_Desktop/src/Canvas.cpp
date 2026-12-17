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
#include "Canvas.h"
#include "TreeCtrl.h"
#include "utilwx.h"
#include "id.h"
#include "Config.h"
#include "Translation.h"
#include <wx/treectrl.h>
#include <wx/wupdlock.h>
#include <algorithm>

using namespace AFS_Core;

using utilwx::tul;
using std::wstring;
using std::vector;
using std::nullopt;

wxBEGIN_EVENT_TABLE(Canvas, wxScrolledWindow)
    EVT_CONTEXT_MENU(Canvas::on_context_menu)
    EVT_TREE_SEL_CHANGED(ID_SRC_TREE_CTRL, Canvas::on_selection_changed)
    EVT_SIZE(Canvas::on_size)
wxEND_EVENT_TABLE()

Canvas::Canvas(wxWindow* parent, const wxString& heading)
 : wxScrolledWindow(parent, ID_SCROLLED_WIN, wxDefaultPosition, wxDefaultSize,
	 wxHSCROLL | wxVSCROLL)
    , other_(nullptr)
{
	heading_ = new wxStaticText(this, wxID_ANY, heading, wxDefaultPosition, wxDefaultSize,
		wxALIGN_CENTRE_HORIZONTAL | wxST_NO_AUTORESIZE);
	heading_->SetFont(heading_->GetFont().Bold());
	long style = wxTR_DEFAULT_STYLE | wxTR_HAS_VARIABLE_ROW_HEIGHT | wxBORDER_THEME;  // [Canvas.md#no-inline-rename]
    tree_ctrl_ = new TreeCtrl(this, ID_SRC_TREE_CTRL, wxDefaultPosition, wxDefaultSize, style);
}

void Canvas::on_size(wxSizeEvent& event)
{
    const wxSize client_size = GetClientSize();
    const int heading_height = heading_->GetBestSize().GetHeight() + 4;
    heading_->SetSize(0, 0, client_size.GetWidth(), heading_height);
    tree_ctrl_->SetSize(0, heading_height, client_size.GetWidth(), client_size.GetHeight() - heading_height);
    event.Skip();
}

wstring Canvas::selected_path() const
{
    auto sel_item = tree_ctrl_->GetSelection();
    return tree_.path(sel_item);
}

void Canvas::show_context_menu(const wxPoint& pos)
{
    wxMenu menu;
    if (wxGetKeyState(WXK_SHIFT)) {
    }
    else {
        menu.Append(tul(id::EditSync), Utilities::translation::translate("context_edit"));
        menu.Append(tul(id::DeleteSync), Utilities::translation::translate("context_delete"));
        PopupMenu(&menu, pos);
    }
}

void Canvas::on_context_menu(wxContextMenuEvent& event)
{
    wxPoint point = event.GetPosition();
    if (point.x == -1 && point.y == -1) {  // (-1,-1) means the menu came from the keyboard
        wxSize size = GetSize();
        point.x = size.x / 2;
        point.y = size.y / 2;
    }
    else {
        select_at(point);
        point = ScreenToClient(point);
    }
    show_context_menu(point);
}

void Canvas::on_right_up(wxMouseEvent& event)
{
    show_context_menu(event.GetPosition());
}

void Canvas::deselect()
{
    auto sel_item=tree_ctrl_->GetSelection();
    if (sel_item != nullptr) {
        tree_ctrl_->SelectItem(sel_item, false);
        tree_ctrl_->ClearFocusedItem();
    }
}

bool Canvas::select_path(const wstring& path)
{
    auto id = tree_.id(path);
    if (id == nullopt)
        return false;
    tree_ctrl_->SelectItem(id.value());
    tree_ctrl_->EnsureVisible(id.value());
    return true;
}

void Canvas::add_node(const SyncItem& item)
{
    nodes_.emplace_back(item.name(), tree_ctrl_->add_branch(source() ? item.source() : item.target(), tree_, item.sync_item_type()));
}

vector<wstring> Canvas::selected_names() const
{
    vector<wstring> names;
    const wxTreeItemId selected = tree_ctrl_->GetSelection();
    for (const auto& [name, node] : nodes_) {
        if (node == selected)
            names.push_back(name);
    }
    return names;
}

bool Canvas::follow(const vector<wstring>& names)
{
    const vector<wstring> own = selected_names();
    const bool selected = std::ranges::find_first_of(own, names) != own.end();
    if (selected || (names.empty() && own.empty()))  // [Canvas.md#follow]
        return selected;
    const auto found = std::ranges::find_if(nodes_, [&names](const auto& node) { return std::ranges::find(names, node.first) != names.end(); });
    following_ = true;
    if (found == nodes_.end())
        deselect();
    else {
        tree_ctrl_->SelectItem(found->second);
        tree_ctrl_->EnsureVisible(found->second);
    }
    following_ = false;
    return found != nodes_.end();
}

void Canvas::on_selection_changed(wxTreeEvent& event)
{
    event.Skip();
    if (!following_ && other_ != nullptr)
        other_->follow(selected_names());
}

void Canvas::select_at(const wxPoint& screen_point)
{
    int flags = 0;
    const wxTreeItemId item = tree_ctrl_->HitTest(tree_ctrl_->ScreenToClient(screen_point), flags);
    if (item.IsOk())
        tree_ctrl_->SelectItem(item);
    else {
        deselect();
        other_->deselect();
    }
}

Canvas::Expansion Canvas::expansion() const
{
    Expansion expanded;
    for (const wxTreeItemId& node : tree_ctrl_->parents())
        expanded[tree_.path(node)] = tree_ctrl_->IsExpanded(node);
    return expanded;
}

void Canvas::restore(const Expansion& expanded)
{
    for (const wxTreeItemId& node : tree_ctrl_->parents()) {
        const auto found = expanded.find(tree_.path(node));
        if (found == expanded.end())
            continue;
        if (found->second)
            tree_ctrl_->Expand(node);
        else
            tree_ctrl_->Collapse(node);
    }
}

void Canvas::update()
{
    const Expansion expanded = expansion();
    const wxWindowUpdateLocker no_flicker(tree_ctrl_);
    following_ = true;
    nodes_.clear();
    tree_.clear();
    tree_ctrl_->update();
    add_data_items();
    restore(expanded);
    following_ = false;
}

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
#include "ItemStatusView.h"
#include "LocalPresence.h"
#include "StrUtil.h"
#include <wx/treectrl.h>
#include <wx/wupdlock.h>
#include <algorithm>
#include <filesystem>
#include <wx/utils.h>
#include <wx/dnd.h>

using namespace AFS_Core;

using utilwx::tul;
using std::wstring;
using std::vector;
using std::nullopt;
using Utilities::translation::translate;

namespace {
const wxString LABEL_SEPARATOR = L"  \u2013  ";
const wxString MISSING_SYMBOL = L"\u26A0 ";
const wxString LOCAL_SYMBOL = L"\U0001F4BB ";
const wxString COMPUTER_SYMBOL = L"\U0001F5A5 ";
const wxString PHONE_SYMBOL = L"\U0001F4F1 ";
const wxString CLOUD_SYMBOL = L"\u2601 ";
const wxString SERVER_SYMBOL = L"\U0001F310 ";

class DropTarget: public wxFileDropTarget {  // [Canvas.md#DropTarget]
    Canvas& canvas_;
public:
    explicit DropTarget(Canvas& canvas): canvas_(canvas) {}
    bool OnDropFiles(wxCoord, wxCoord, const wxArrayString& dropped) override
    {
        if (dropped.empty())
            return false;
        canvas_.on_dropped(dropped.front().ToStdWstring());
        return true;
    }
};

wxString location_label(const SshAccount& account)  // [Canvas.md#locations]
{
    const wxString name = wxString::FromUTF8(account.name());
    if (const auto device = Config::instance().find_device(account.name()))
        return (device->computer() ? COMPUTER_SYMBOL : PHONE_SYMBOL) + wxString::FromUTF8(device->name);
    const bool cloud = account.webdav() || account.one_drive() || account.google_drive() || account.dropbox() || account.s3();
    return (cloud ? CLOUD_SYMBOL : SERVER_SYMBOL) + name;
}

bool remote(const wstring& path)  // [Canvas.md#remote]
{
    return SyncItem(L"", SyncItemType::Tree, path, L"", L"*").ssh_source();
}
}

wxBEGIN_EVENT_TABLE(Canvas, wxScrolledWindow)
    EVT_CONTEXT_MENU(Canvas::on_context_menu)
    EVT_TREE_SEL_CHANGED(ID_SRC_TREE_CTRL, Canvas::on_selection_changed)
    EVT_TREE_ITEM_ACTIVATED(ID_SRC_TREE_CTRL, Canvas::on_item_activated)
    EVT_TREE_KEY_DOWN(ID_SRC_TREE_CTRL, Canvas::on_key_down)
    EVT_MENU(tul(id::OpenFolder), Canvas::on_open_folder)
    EVT_MENU(tul(id::NewSyncHere), Canvas::on_new_sync_here)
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
	long style = wxTR_DEFAULT_STYLE | wxTR_HIDE_ROOT | wxTR_LINES_AT_ROOT | wxTR_HAS_VARIABLE_ROW_HEIGHT | wxBORDER_THEME;  // [Canvas.md#no-inline-rename]
    tree_ctrl_ = new TreeCtrl(this, ID_SRC_TREE_CTRL, wxDefaultPosition, wxDefaultSize, style);
    tree_ctrl_->SetDropTarget(new DropTarget(*this));
    tree_ctrl_->Bind(wxEVT_TREE_ITEM_GETTOOLTIP, &Canvas::on_item_tooltip, this);  // [Canvas.md#on_item_tooltip]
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

wstring Canvas::selected_name() const
{
    const vector<wstring> others = other_->selected_names();
    for (const wstring& name : selected_names()) {
        if (std::ranges::find(others, name) != others.end())
            return name;
    }
    return L"";
}

wstring Canvas::folder_of_selection() const
{
    const std::filesystem::path path = selected_path();
    const auto item = Config::instance().find_by_name(selected_name());
    return item && item->sync_item_type() == SyncItemType::File ? path.parent_path().wstring() : path.wstring();
}

void Canvas::append_open_folder(wxMenu& menu) const
{
    menu.Append(tul(id::OpenFolder), translate("context_open_folder"))->Enable(!remote(selected_path()));
}

void Canvas::fill_context_menu(wxMenu& menu) const
{
    if (const auto item = Config::instance().find_by_name(selected_name())) {
        menu.Append(tul(id::EditSync), translate("context_edit"));
        menu.AppendCheckItem(tul(id::ToggleSyncEnabled), translate("context_active"))->Check(item->enabled());
        append_open_folder(menu);
        menu.AppendSeparator();
        menu.Append(tul(id::DeleteSync), translate("context_delete"));
    }
    else if (!selected_path().empty() && !is_location(tree_ctrl_->GetSelection())) {
        menu.Append(tul(id::NewSyncHere), translate("context_new_sync_here"));
        append_open_folder(menu);
    }
    else
        menu.Append(tul(id::File_new_Synchronization), translate("menu_new_synchronisation"));
}

void Canvas::show_context_menu(const wxPoint& pos)
{
    wxMenu menu;
    fill_context_menu(menu);
    PopupMenu(&menu, pos);
}

void Canvas::on_open_folder(wxCommandEvent&)
{
    const wstring folder = folder_of_selection();
    std::error_code ignored;
    if (!std::filesystem::is_directory(folder, ignored) || !wxLaunchDefaultApplication(folder))
        wxMessageBox(translate("folder_not_found", {folder}), translate("error"), wxOK | wxICON_ERROR, this);
}

void Canvas::on_dropped(const wstring& dropped)
{
    const std::filesystem::path path = dropped;
    std::error_code ignored;
    const bool file_on_target = !source() && std::filesystem::is_regular_file(path, ignored);
    auto* const request = new wxCommandEvent(wxEVT_MENU, tul(id::NewSyncHere));
    request->SetString((file_on_target ? path.parent_path() : path).wstring());
    request->SetInt(source());
    wxQueueEvent(GetParent(), request);
}

void Canvas::on_new_sync_here(wxCommandEvent& event)
{
    event.SetString(selected_path());
    event.SetInt(source());
    event.Skip();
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

std::set<wstring> Canvas::kept_paths() const
{
    std::set<wstring> kept;
    std::map<wstring, std::set<wstring>> below;
    for (const SyncItem& item : Config::instance().syncitems()) {
        const vector<wstring> steps = TreeCtrl::prefixes(source() ? item.source() : item.target());
        for (size_t step = 1; step < steps.size(); ++step)
            below[steps[step - 1]].insert(steps[step]);
        if (!steps.empty())
            kept.insert(steps.back());
    }
    for (const auto& [path, folders] : below) {
        if (folders.size() > 1)
            kept.insert(path);
    }
    return kept;
}

wxTreeItemId Canvas::location_of(const SyncItem& item)
{
    const auto* const remote_side = dynamic_cast<const SshPath*>(source() ? item.source_path() : item.target_path());
    if (remote_side == nullptr)
        return local_;
    const wstring prefix = util::string_to_wstring(remote_side->account().name()) + L":";
    if (!tree_.id(prefix))
        tree_.add_node(tree_ctrl_->root_id(), tree_ctrl_->add_location(location_label(remote_side->account())), prefix);
    return tree_ctrl_->root_id();
}

bool Canvas::is_location(wxTreeItemId node) const
{
    return node.IsOk() && tree_ctrl_->GetItemParent(node) == tree_ctrl_->root_id();
}

void Canvas::add_node(const SyncItem& item)
{
    nodes_.emplace_back(item.name(), tree_ctrl_->add_branch(location_of(item), source() ? item.source() : item.target(), tree_, item.sync_item_type(), kept_));
    tree_ctrl_->SetItemBold(nodes_.back().second);
}

vector<wstring> Canvas::names_of(wxTreeItemId node) const
{
    vector<wstring> names;
    for (const auto& [name, own_node] : nodes_) {
        if (own_node == node)
            names.push_back(name);
    }
    return names;
}

vector<wstring> Canvas::selected_names() const
{
    return names_of(tree_ctrl_->GetSelection());
}

wxString Canvas::description(wxTreeItemId node, bool with_status, std::optional<wxColour>* colour) const
{
    vector<SyncItem> items;
    for (const wstring& name : names_of(node)) {
        if (const auto item = Config::instance().find_by_name(name))
            items.push_back(*item);
    }
    const item_status_view::Cell cell = item_status_view::node(items, with_status);
    if (colour != nullptr)
        *colour = cell.colour;
    return cell.text;
}

vector<wstring> Canvas::local_paths() const
{
    vector<wstring> paths;
    for (const auto& node : nodes_) {
        if (const wstring path = tree_.path(node.second); !path.empty() && !remote(path))
            paths.push_back(path);
    }
    return paths;
}

bool Canvas::missing(wxTreeItemId node) const
{
    return presence_ != nullptr && presence_->missing(tree_.path(node), source());
}

void Canvas::show_status(wxTreeItemId node)
{
    std::optional<wxColour> colour;
    const wxString about = LABEL_SEPARATOR + description(node, source(), &colour);
    const bool gone = missing(node);
    const wxString label = gone ? MISSING_SYMBOL + tree_ctrl_->folder(node) + L" (" + translate("tree_missing") + L")" + about : tree_ctrl_->folder(node) + about;
    if (tree_ctrl_->GetItemText(node) == label)
        return;
    tree_ctrl_->SetItemText(node, label);
    tree_ctrl_->SetItemTextColour(node, gone ? item_status_view::problem_colour() : colour.value_or(wxNullColour));
}

void Canvas::on_item_tooltip(wxTreeEvent& event)
{
    if (names_of(event.GetItem()).empty())
        event.Skip();
    else if (missing(event.GetItem()))
        event.SetToolTip(tree_ctrl_->folder(event.GetItem()) + L" (" + translate("tree_missing") + L")\n" + description(event.GetItem(), true));
    else
        event.SetToolTip(description(event.GetItem(), true));
}

void Canvas::refresh_status()
{
    for (const auto& node : nodes_)
        show_status(node.second);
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

void Canvas::request(int command)
{
    wxQueueEvent(this, new wxCommandEvent(wxEVT_MENU, command));
}

void Canvas::on_item_activated(wxTreeEvent& event)
{
    if (names_of(event.GetItem()).empty())
        event.Skip();
    else
        request(tul(id::EditSync));
}

void Canvas::on_key_down(wxTreeEvent& event)
{
    const int key = event.GetKeyCode();
    if ((key == WXK_DELETE || key == WXK_NUMPAD_DELETE) && !selected_names().empty())
        request(tul(id::DeleteSync));
    else
        event.Skip();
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
    local_ = tree_ctrl_->add_location(LOCAL_SYMBOL + translate("tree_root"));
    kept_ = kept_paths();
    add_data_items();
    refresh_status();
    tree_ctrl_->ExpandAll();
    restore(expanded);
    following_ = false;
}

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
#include "TreeCtrl.h"
#include "wx/artprov.h"
#include "../icons/icon1.xpm"
#include "../icons/icon2.xpm"
#include "../icons/icon3.xpm"
#include "../icons/icon4.xpm"
#include "../icons/icon5.xpm"

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
	#include <wx/wx.h>
	#include <wx/treebase.h>
    #include <wx/treectrl.h>
#endif
#include <vector>
#include <algorithm>
#include <boost/algorithm/string.hpp>
#include <map>
#include <memory>
#include <string>
#include <optional>
#include <wx/treebase.h>
#include "Canvas.h"
#include <UtilitiesConfig.h>
import afs_desktop.tree_item_data;
import afs_desktop.tree;
import afs_core.config;
import utilities.translation;

using namespace AFS_Core;

using std::wstring;
using std::vector;
using std::nullopt;

namespace {
constexpr int NO_IMAGE = -1;
}

TreeCtrl::TreeCtrl(Canvas* parent, const wxWindowID id,
    const wxPoint& pos, const wxSize& size, long style)
    : wxTreeCtrl(parent, id, pos, size, style)
{
    create_image_list();
    add_root_item_to_tree();
}

void TreeCtrl::add_root_item_to_tree()
{
    const wxString label = translation::translate("tree_root");
    root_id_ = AddRoot(label, TreeCtrlIcon_Folder, TreeCtrlIcon_Folder, new TreeItemData(label));
    if (!HasFlag(wxTR_HIDE_ROOT) /* && image != -1*/)
    {
        SetItemImage(root_id_, TreeCtrlIcon_FolderOpened, wxTreeItemIcon_Expanded);
    }
}


void TreeCtrl::create_image_list(int size)
{
    if (size == -1)
    {
        SetImageList(NULL);
        return;
    }
    if (size == 0)
        size = image_size_;
    else
        image_size_ = size;

    wxImageList* images = new wxImageList(size, size, true);

    wxIcon icons[5];  // should correspond to the TreeCtrlIcon_xxx enum
    icons[TreeCtrlIcon_File] = wxIcon(icon1_xpm);
    icons[TreeCtrlIcon_FileSelected] = wxIcon(icon2_xpm);
    icons[TreeCtrlIcon_Folder] = wxIcon(icon3_xpm);
    icons[TreeCtrlIcon_FolderSelected] = wxIcon(icon4_xpm);
    icons[TreeCtrlIcon_FolderOpened] = wxIcon(icon5_xpm);
    for (size_t i = 0; i < WXSIZEOF(icons); i++)
    {
        int size_orig = icons[0].GetWidth();
        if (size == size_orig)
        {
            images->Add(icons[i]);
        }
        else
        {
            images->Add(wxBitmap(wxBitmap(icons[i]).ConvertToImage().Rescale(size, size)));
        }
    }
    AssignImageList(images);
}

void TreeCtrl::create_state_image_list(bool /*del*/)
{
}

wxTreeItemId TreeCtrl::root_id() const
{
    return root_id_;
}

wxTreeItemId TreeCtrl::add_location(const wxString& label)
{
    return AppendItem(root_id_, label, NO_IMAGE, NO_IMAGE, new TreeItemData(label));
}

vector<wstring> TreeCtrl::prefixes(const wstring& l)
{
    vector<wstring> names;
    const wchar_t separator = l.find(L'\\') != wstring::npos ? L'\\' : L'/';  // [TreeCtrl.md#separator-detected-from-path]
    boost::split(names, l, [separator](wchar_t c) { return c == separator; });
    std::erase_if(names, [](const wstring& name) { return name.empty(); });  // [TreeCtrl.md#empty-segments-removed]
    vector<wstring> found;
    wstring path = l.substr(0, l.find_first_not_of(separator));  // [TreeCtrl.md#leading-separator-restored]
    for (const wstring& name : names) {
        path += name;
        found.push_back(path);
        path += separator;
    }
    return found;
}

wxTreeItemId TreeCtrl::add_folder(wxTreeItemId parent, const wstring& label, std::optional<SyncItemType> end_of)
{
    const wxTreeItemId id = AppendItem(parent, label, TreeCtrlIcon_File, TreeCtrlIcon_File, new TreeItemData(label));
    if (!end_of)
        SetItemImage(id, TreeCtrlIcon_FolderOpened, wxTreeItemIcon_Normal);
    else if (*end_of == SyncItemType::File)
        SetItemImage(id, TreeCtrlIcon_FileSelected, wxTreeItemIcon_Selected);
    else {
        SetItemImage(id, TreeCtrlIcon_Folder, wxTreeItemIcon_Normal);
        SetItemImage(id, TreeCtrlIcon_FolderSelected, wxTreeItemIcon_Selected);
        SetItemImage(id, TreeCtrlIcon_FolderOpened, wxTreeItemIcon_Expanded);
    }
    return id;
}

wxTreeItemId TreeCtrl::add_branch(wxTreeItemId parent, const wstring& l, Tree& tree, SyncItemType sync_type, const std::set<wstring>& kept)
{
    const vector<wstring> steps = prefixes(l);
    wxTreeItemId id = parent;
    size_t shown = 0;  // [TreeCtrl.md#chains]
    for (const wstring& path : steps) {
        const bool last = &path == &steps.back();
        if (const auto known = tree.id(path)) {
            id = *known;
            shown = path.size() + (GetItemParent(id) == root_id_ ? 0 : 1);
        }
        else if (last || kept.contains(path)) {
            const wxTreeItemId above = id;
            id = add_folder(above, path.substr(shown), last ? std::optional(sync_type) : nullopt);
            if (last)
                tree.add_leaf(above, id, path, nullptr);
            else
                tree.add_node(above, id, path);
            shown = path.size() + 1;
        }
    }
    return id;
}

void TreeCtrl::update()
{
    DeleteAllItems();
    add_root_item_to_tree();
}

void TreeCtrl::collect_parents(wxTreeItemId node, vector<wxTreeItemId>& found) const
{
    if (!node.IsOk() || !ItemHasChildren(node))
        return;
    if (node != root_id_)  // the hidden root can be neither expanded nor collapsed
        found.push_back(node);
    wxTreeItemIdValue cookie;
    for (wxTreeItemId child = GetFirstChild(node, cookie); child.IsOk(); child = GetNextChild(node, cookie))
        collect_parents(child, found);
}

wxString TreeCtrl::folder(wxTreeItemId node) const
{
    const TreeItemData* const data = dynamic_cast<TreeItemData*>(GetItemData(node));
    return data != nullptr ? data->get_desc() : GetItemText(node);
}

vector<wxTreeItemId> TreeCtrl::parents() const
{
    vector<wxTreeItemId> found;
    collect_parents(GetRootItem(), found);
    return found;
}

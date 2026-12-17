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

class GridCtrl;
class wxSearchCtrl;

class GridWindow: public wxScrolledWindow {
public:
    GridWindow(wxWindow* parent);
    GridWindow() {}
    std::wstring get_selected() const;
    std::vector<std::wstring> selected_names() const;
    void select(const std::wstring& name);
    void update();
    void refresh_status();

    void on_size(wxSizeEvent& event);
private:
    void on_filter(wxCommandEvent&);  // [GridWindow.md#filter]
    void on_filter_cancelled(wxCommandEvent&);
    void on_find(wxCommandEvent&);
    GridCtrl* grid_ctrl_ = nullptr;
    wxSearchCtrl* filter_ = nullptr;
    wxDECLARE_NO_COPY_CLASS(GridWindow);
    wxDECLARE_EVENT_TABLE();
};



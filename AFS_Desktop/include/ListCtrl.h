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

class ListCtrl: public wxListCtrl {
public:
    ListCtrl(wxWindow* parent, const wxWindowID id, const wxPoint& pos, const wxSize& size, long style);
    void add_data_items();
    std::wstring get_selected() const;
    void update();
    void refresh_status();  // [ListCtrl.md#refresh_status]
    static constexpr int NAME_COLUMN = 0;
    static constexpr int STATUS_COLUMN = 1;
private:
    bool show_status(long row);
    void fit_columns();  // [ListCtrl.md#fit_columns]
    int fitting_width(int column, int minimum) const;
    void on_double_click(wxMouseEvent& evt);
    wxDECLARE_EVENT_TABLE();
};


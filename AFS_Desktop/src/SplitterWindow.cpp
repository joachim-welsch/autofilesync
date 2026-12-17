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
#include "SplitterWindow.h"

#include "wx/wxprec.h"

#ifndef WX_PRECOMP
    #include "wx/log.h"
    #include "wx/frame.h"
    #include "wx/menu.h"
    #include "wx/dcmirror.h"
#endif

#include "SourceCanvas.h"
#include "TargetCanvas.h"
#include <algorithm>

wxBEGIN_EVENT_TABLE(SplitterWindow, wxSplitterWindow)
    EVT_SPLITTER_SASH_POS_CHANGED(wxID_ANY, SplitterWindow::on_position_changed)
    EVT_SPLITTER_SASH_POS_CHANGING(wxID_ANY, SplitterWindow::on_position_changing)

    EVT_SPLITTER_DCLICK(wxID_ANY, SplitterWindow::on_double_click)

    EVT_SPLITTER_UNSPLIT(wxID_ANY, SplitterWindow::on_unsplit_event)
wxEND_EVENT_TABLE()

SplitterWindow::SplitterWindow(wxFrame *parent)
                : wxSplitterWindow(parent, wxID_ANY,
                                   wxDefaultPosition, wxDefaultSize,
                                   wxSP_3D | wxSP_LIVE_UPDATE |
                                   wxCLIP_CHILDREN /* | wxSP_NO_XP_THEME */ )
{
    parent_ = parent;
    left_ = new SourceCanvas(this);
    right_ = new TargetCanvas(this);
    right_->other(left_);
    left_->other(right_);
    update();
}

void SplitterWindow::on_position_changed(wxSplitterEvent& event)
{
    event.Skip();
}

void SplitterWindow::on_position_changing(wxSplitterEvent& event)
{
    event.Skip();
}

void SplitterWindow::on_double_click(wxSplitterEvent& event)
{
    event.Skip();
}

void SplitterWindow::on_unsplit_event(wxSplitterEvent& event)
{
    event.Skip();
}

void SplitterWindow::split_vertically()
{
    SplitVertically(left_, right_, 100);
}

void SplitterWindow::on_select_root()
{
    left_->on_select_root();
}

void SplitterWindow::update()  // [SplitterWindow.md#update]
{
    const std::wstring sync_name = get_selected(), source = left_->selected_path(), target = right_->selected_path();
    left_->update();
    right_->update();
    if (!select(sync_name) && !left_->select_path(source))
        right_->select_path(target);
}

void SplitterWindow::refresh_status()
{
    left_->refresh_status();
    right_->refresh_status();
}

void SplitterWindow::set_size(int x, int y, int width, int height, int size_flags)
{
    SetSize(x, y, width, height, size_flags);
    left_->SetSize(x, y, width, height);
    right_->SetSize(x, y, width, height);
}

std::wstring SplitterWindow::get_selected() const
{
    const std::vector<std::wstring> targets = right_->selected_names();
    for (const std::wstring& name : left_->selected_names()) {
        if (std::ranges::find(targets, name) != targets.end())
            return name;
    }
    return L"";
}

bool SplitterWindow::select(const std::wstring& sync_name)
{
    return !sync_name.empty() && left_->follow({sync_name}) && right_->follow({sync_name});
}

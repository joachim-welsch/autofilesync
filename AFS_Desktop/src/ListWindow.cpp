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
#include "ListWindow.h"
#include "ListCtrl.h"
#include <UtilitiesConfig.h>
import afs_desktop.utilwx;
import afs_desktop.id;
import utilities.translation;
using namespace AFS_Core;

using std::wstring;
using utilwx::tul;

ListWindow::ListWindow(wxWindow *parent)
    : wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                       wxHSCROLL | wxVSCROLL)
{
  list_ctrl_ =
      new ListCtrl(this, tul(id::ListCtrl), wxDefaultPosition, wxDefaultSize,
                   wxLC_REPORT | wxLC_SINGLE_SEL | wxBORDER_THEME);
  wxBoxSizer *const sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(list_ctrl_, wxSizerFlags(2).Expand().Border());
  SetSizer(sizer);
  SetClientSize(GetBestSize());
  list_ctrl_->add_data_items();
}

wstring ListWindow::get_selected() const { return list_ctrl_->get_selected(); }

void ListWindow::select(const wstring &name) { list_ctrl_->select(name); }

void ListWindow::update()
{
  list_ctrl_->update();
  SetClientSize(GetBestSize());
}

void ListWindow::refresh_status() { list_ctrl_->refresh_status(); }

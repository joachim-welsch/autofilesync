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
#include "GridWindow.h"

#include "GridCtrl.h"
#include <wx/srchctrl.h>
#include <UtilitiesConfig.h>
import afs_desktop.utilwx;
import afs_desktop.id;
import utilities.translation;
using namespace AFS_Core;

using std::wstring;
using utilwx::tul;

wxBEGIN_EVENT_TABLE(GridWindow, wxScrolledWindow) EVT_SIZE(GridWindow::on_size)
    EVT_TEXT(tul(id::GridFilter), GridWindow::on_filter)
        EVT_SEARCHCTRL_CANCEL_BTN(tul(id::GridFilter),
                                  GridWindow::on_filter_cancelled)
            EVT_MENU(wxID_FIND, GridWindow::on_find) wxEND_EVENT_TABLE()

                GridWindow::GridWindow(wxWindow *parent)
    : wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                       wxHSCROLL | wxVSCROLL)
{
  grid_ctrl_ =
      new GridCtrl(this, tul(id::GridCtrl), wxDefaultPosition, wxDefaultSize);
  filter_ =
      new wxSearchCtrl(this, tul(id::GridFilter)); // [GridWindow.md#filter]
  filter_->SetDescriptiveText(
      Utilities::translation::translate("grid_filter_hint"));
  filter_->ShowCancelButton(true);
  wxAcceleratorEntry find(wxACCEL_CTRL, 'F', wxID_FIND);
  SetAcceleratorTable(wxAcceleratorTable(1, &find));
  wxBoxSizer *const sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(filter_, wxSizerFlags().Expand());
  sizer->Add(grid_ctrl_, wxSizerFlags(2).Expand().Expand());
  SetSizer(sizer);
  SetClientSize(GetBestSize());
  grid_ctrl_->add_data_items();
}

wstring GridWindow::get_selected() const { return grid_ctrl_->get_selected(); }

std::vector<wstring> GridWindow::selected_names() const
{
  return grid_ctrl_->selected_names();
}

void GridWindow::select(const wstring &name) { grid_ctrl_->select(name); }

void GridWindow::update()
{
  grid_ctrl_->update();
  SetClientSize(GetBestSize());
}

void GridWindow::refresh_status() { grid_ctrl_->refresh_status(); }

void GridWindow::on_filter(wxCommandEvent &)
{
  grid_ctrl_->filter(filter_->GetValue());
}

void GridWindow::on_filter_cancelled(wxCommandEvent &) { filter_->Clear(); }

void GridWindow::on_find(wxCommandEvent &)
{
  filter_->SetFocus();
  filter_->SelectAll();
}

void GridWindow::on_size(wxSizeEvent &event)
{
  if (grid_ctrl_) {
    grid_ctrl_->adjust_column_widths(event.GetSize().GetWidth());
  }
  event.Skip();
}

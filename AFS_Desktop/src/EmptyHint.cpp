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
#include "EmptyHint.h"
#include <wx/button.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/dnd.h>
#include <wx/menu.h>
#include <functional>
#include <string>
#include <cstdint>
#include <chrono>
#include <set>
#include <vector>
#include <memory>
#include <optional>
#include <UtilitiesConfig.h>
import afs_desktop.view_commands;
import afs_desktop.id;
import afs_desktop.utilwx;
import utilities.translation;
using namespace AFS_Core;

using Utilities::translation::translate;
using utilwx::tul;

namespace {
constexpr int GAP = 12;
constexpr int TEXT_WIDTH = 420; // [EmptyHint.md#EmptyHint]
constexpr double TITLE_SCALE = 1.4;

wxStaticText *add_text(wxWindow *parent, wxSizer *sizer, const char *msgid)
{
  auto *const text =
      new wxStaticText(parent, wxID_ANY, translate(msgid), wxDefaultPosition,
                       wxDefaultSize, wxALIGN_CENTRE_HORIZONTAL);
  text->Wrap(parent->FromDIP(TEXT_WIDTH));
  sizer->Add(text,
             wxSizerFlags().Centre().Border(wxBOTTOM, parent->FromDIP(GAP)));
  return text;
}
} // namespace

EmptyHint::EmptyHint(wxWindow *parent) : wxPanel(parent, tul(id::EmptyHint))
{
  auto *const column = new wxBoxSizer(wxVERTICAL);
  wxStaticText *const title = add_text(this, column, "empty_hint_title");
  title->SetFont(title->GetFont().Scaled(TITLE_SCALE).Bold());
  add_text(this, column, "empty_hint_text");
  auto *const buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(new wxButton(this, tul(id::File_new_Synchronization),
                            translate("menu_new_synchronisation")),
               wxSizerFlags().Border(wxRIGHT, FromDIP(GAP)));
  buttons->Add(new wxButton(this, tul(id::File_new_from_template),
                            translate("menu_new_from_template")));
  column->Add(buttons, wxSizerFlags().Centre().Border(wxBOTTOM, FromDIP(GAP)));
  add_text(this, column, "empty_hint_drop");
  auto *const centred = new wxBoxSizer(wxVERTICAL);
  centred->AddStretchSpacer();
  centred->Add(column, wxSizerFlags().Centre());
  centred->AddStretchSpacer();
  SetSizer(centred);
  Bind(wxEVT_BUTTON, &EmptyHint::on_button, this);
  SetDropTarget(new view_commands::PathDropTarget(
      [this](const std::wstring &path) { on_dropped(path); }));
}

void EmptyHint::on_button(wxCommandEvent &event)
{
  view_commands::request(*this, event.GetId());
}

void EmptyHint::on_dropped(const std::wstring &path) // [EmptyHint.md#drop]
{
  view_commands::request_new_sync(*this, path, true);
}

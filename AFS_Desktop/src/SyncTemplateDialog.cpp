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
#include "SyncTemplateDialog.h"
#include <wx/filename.h>
#include <UtilitiesConfig.h>
import afs_desktop.utilwx;
import afs_core.config;
import utilities.translation;

using namespace AFS_Core;
using translation::translate;

namespace {
constexpr uint16_t BACKUP_GENERATIONS = 5; // [SyncTemplateDialog.md#templates]
constexpr uint16_t TEMPLATE_CYCLE_SECONDS = 60;
constexpr int BORDER = 10;

const char *name_id(SyncTemplate which)
{
  switch (which) {
  case SyncTemplate::Backup:
    return "template_name_backup";
  case SyncTemplate::Mirror:
    return "template_name_mirror";
  default:
    return "template_name_both_ways";
  }
}

wxString
unique_name(const wxString &wanted) // [SyncTemplateDialog.md#unique_name]
{
  wxString name = wanted;
  for (int n = 2; Config::instance().find_by_name(name.ToStdWstring()); ++n)
    name = wxString::Format("%s (%d)", wanted, n);
  return name;
}

wxString folder_name(const wxString &path)
{
  const wxString name = wxFileName(path).GetFullName();
  return name.empty() ? path : name;
}

CompareItems by_time_and_size() // [SyncTemplateDialog.md#templates]
{
  CompareItems criteria;
  criteria.content(false);
  criteria.time(true);
  criteria.size(true);
  return criteria;
}
} // namespace

std::optional<SyncItem> sync_template_item(
    SyncTemplate which, const wxString &source,
    const wxString &target) // [SyncTemplateDialog.md#sync_template_item]
{
  if (source.empty() || target.empty() ||
      wxFileName(source, wxEmptyString)
          .SameAs(wxFileName(target, wxEmptyString)))
    return std::nullopt;
  const wxString name = unique_name(
      translate(name_id(which), {folder_name(source).ToStdWstring()}));
  SyncItem item(name.ToStdWstring(), SyncItemType::Tree, source.ToStdWstring(),
                target.ToStdWstring(), L"*");
  item.compare_items(by_time_and_size());
  item.sync_cycle(TEMPLATE_CYCLE_SECONDS);
  item.watch_changes(true);
  item.father_son_principle(which == SyncTemplate::Backup);
  item.max_generations(which == SyncTemplate::Backup ? BACKUP_GENERATIONS : 0);
  item.delete_in_target(which == SyncTemplate::Mirror);
  item.two_way_sync(which == SyncTemplate::BothWays);
  item.track_moves(which == SyncTemplate::BothWays);
  item.conflict_copies(true);
  return item;
}

SyncTemplateDialog::SyncTemplateDialog(wxWindow *parent, const wxString &title)
    : wxDialog(parent, wxID_ANY, title)
{
  wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
  const wxString choices[] = {translate("template_backup"),
                              translate("template_mirror"),
                              translate("template_both_ways")};
  templates_ =
      new wxRadioBox(this, ID_SYNC_TEMPLATE_RADIO, translate("template_what"),
                     wxDefaultPosition, wxDefaultSize, WXSIZEOF(choices),
                     choices, 1, wxRA_SPECIFY_COLS);
  sizer->Add(templates_, 0, wxEXPAND | wxALL, FromDIP(BORDER));
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, FromDIP(8), FromDIP(8));
  grid->AddGrowableCol(1);
  grid->Add(new wxStaticText(this, wxID_STATIC, utilwx::field_label("source")),
            0, wxALIGN_CENTER_VERTICAL);
  source_ = new wxDirPickerCtrl(this, ID_SYNC_TEMPLATE_SOURCE, wxEmptyString,
                                wxDirSelectorPromptStr, wxDefaultPosition,
                                wxDefaultSize,
                                wxDIRP_USE_TEXTCTRL | wxDIRP_DIR_MUST_EXIST);
  grid->Add(source_, 1, wxEXPAND);
  grid->Add(new wxStaticText(this, wxID_STATIC, utilwx::field_label("target")),
            0, wxALIGN_CENTER_VERTICAL);
  target_ = new wxDirPickerCtrl(this, ID_SYNC_TEMPLATE_TARGET, wxEmptyString,
                                wxDirSelectorPromptStr, wxDefaultPosition,
                                wxDefaultSize, wxDIRP_USE_TEXTCTRL);
  grid->Add(target_, 1, wxEXPAND);
  sizer->Add(grid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(BORDER));
  sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL,
             FromDIP(BORDER));
  Bind(wxEVT_BUTTON, &SyncTemplateDialog::on_ok, this, wxID_OK);
  SetSizer(sizer);
  SetMinSize(FromDIP(wxSize(560, -1)));
  Fit();
  Centre();
}

void SyncTemplateDialog::on_ok(
    wxCommandEvent &event) // [SyncTemplateDialog.md#on_ok]
{
  const auto item =
      sync_template_item(static_cast<SyncTemplate>(templates_->GetSelection()),
                         source_->GetPath(), target_->GetPath());
  if (!item || !wxFileName::DirExists(source_->GetPath())) {
    wxMessageBox(translate("template_folders_missing"),
                 translate("validation_error"), wxOK | wxICON_WARNING, this);
    return;
  }
  Config::instance().add(*item);
  created_ = true;
  event.Skip();
}

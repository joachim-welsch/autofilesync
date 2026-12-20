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
#include "RestoreTreeDialog.h"
#include <wx/dirdlg.h>
#include "SshAccountSelectDialog.h"
#include "SshDirDialog.h"
#include <UtilitiesConfig.h>
import afs_desktop.text_resources;
import afs_desktop.utilwx;
import afs_core.config;
import utilities.translation;

using namespace AFS_Core;
using translation::translate;

namespace {
constexpr int BORDER = 10;
constexpr int TEXT_WRAP_WIDTH = 560;

wxString count(std::size_t number) { return wxString::Format("%zu", number); }
} // namespace

RestoreTreeDialog::RestoreTreeDialog(wxWindow *parent, const wxString &title)
    : wxDialog(parent, wxID_ANY, title)
{
  wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
  wxStaticText *explanation = new wxStaticText(
      this, wxID_STATIC, translate("restore_tree_explanation"));
  explanation->Wrap(FromDIP(TEXT_WRAP_WIDTH));
  sizer->Add(explanation, 0, wxALL, FromDIP(BORDER));
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, FromDIP(8), FromDIP(8));
  grid->AddGrowableCol(1);
  grid->Add(new wxStaticText(this, wxID_STATIC,
                             utilwx::field_label("restore_tree_encrypted")),
            0, wxALIGN_CENTER_VERTICAL);
  wxBoxSizer *encrypted_row = new wxBoxSizer(wxHORIZONTAL);
  encrypted_ = new wxComboBox(this, ID_RESTORE_TREE_ENCRYPTED);
  encrypted_row->Add(encrypted_, 1, wxALIGN_CENTER_VERTICAL);
  encrypted_row->Add(new wxButton(this, ID_RESTORE_TREE_FOLDER_BUTTON,
                                  translate("button_choose")),
                     0, wxLEFT, FromDIP(4));
  encrypted_row->Add(new wxButton(this, ID_RESTORE_TREE_SERVER_BUTTON,
                                  translate("button_server")),
                     0, wxLEFT, FromDIP(4));
  grid->Add(encrypted_row, 1, wxEXPAND);
  grid->Add(new wxStaticText(this, wxID_STATIC,
                             utilwx::field_label("restore_tree_destination")),
            0, wxALIGN_CENTER_VERTICAL);
  destination_ = new wxDirPickerCtrl(
      this, ID_RESTORE_TREE_DESTINATION, wxEmptyString, wxDirSelectorPromptStr,
      wxDefaultPosition, wxDefaultSize, wxDIRP_USE_TEXTCTRL);
  grid->Add(destination_, 1, wxEXPAND);
  sizer->Add(grid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(BORDER));
  versions_check_ = new wxCheckBox(this, ID_RESTORE_TREE_VERSIONS_CHECK,
                                   translate("restore_tree_with_versions"));
  sizer->Add(versions_check_, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(BORDER));
  state_ = new wxStaticText(this, ID_RESTORE_TREE_STATE, wxEmptyString,
                            wxDefaultPosition, wxDefaultSize,
                            wxST_ELLIPSIZE_MIDDLE | wxST_NO_AUTORESIZE);
  sizer->Add(state_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM,
             FromDIP(BORDER));
  wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
  start_button_ = new wxButton(this, ID_RESTORE_TREE_START,
                               translate("restore_tree_start"));
  buttons->AddStretchSpacer();
  buttons->Add(start_button_, 0, wxRIGHT, FromDIP(4));
  buttons->Add(new wxButton(this, wxID_CANCEL, translate("button_close")));
  sizer->Add(buttons, 0, wxEXPAND | wxALL, FromDIP(BORDER));
  add_encrypted_targets();
  Bind(wxEVT_BUTTON, &RestoreTreeDialog::on_choose_folder, this,
       ID_RESTORE_TREE_FOLDER_BUTTON);
  Bind(wxEVT_BUTTON, &RestoreTreeDialog::on_choose_server, this,
       ID_RESTORE_TREE_SERVER_BUTTON);
  Bind(wxEVT_BUTTON, &RestoreTreeDialog::on_start, this, ID_RESTORE_TREE_START);
  Bind(wxEVT_BUTTON, &RestoreTreeDialog::on_close, this, wxID_CANCEL);
  SetSizer(sizer);
  SetMinSize(FromDIP(wxSize(TEXT_WRAP_WIDTH + 2 * BORDER, -1)));
  Fit();
  Centre();
}

RestoreTreeDialog::~RestoreTreeDialog() // [RestoreTreeDialog.md#worker]
{
  closing_ = true;
  stop_ = true;
  if (worker_.joinable())
    worker_.join();
}

void RestoreTreeDialog::
    add_encrypted_targets() // [RestoreTreeDialog.md#encrypted-targets]
{
  for (const SyncItem &item : Config::instance().syncitems())
    if (item.encrypt_target() &&
        encrypted_->FindString(item.target()) == wxNOT_FOUND)
      encrypted_->Append(item.target());
  if (encrypted_->GetCount() > 0)
    encrypted_->SetSelection(0);
}

void RestoreTreeDialog::on_choose_folder(wxCommandEvent &)
{
  wxDirDialog dialog(this, translate("restore_tree_encrypted"),
                     encrypted_->GetValue(),
                     wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
  if (dialog.ShowModal() == wxID_OK)
    encrypted_->SetValue(dialog.GetPath());
}

void RestoreTreeDialog::on_choose_server(
    wxCommandEvent &) // [RestoreTreeDialog.md#on_choose_server]
{
  SshAccountSelectDialog accounts(this);
  if (accounts.ShowModal() != wxID_OK || !accounts.get_selected_account())
    return;
  const SshAccount account = *accounts.get_selected_account();
  SshDirDialog directories(this, txt::select_ssh_dir(), account, "/");
  if (directories.ShowModal() == wxID_OK)
    encrypted_->SetValue(wxString::FromUTF8(account.name()) + ":" +
                         directories.get_path());
}

void RestoreTreeDialog::show_running(bool running)
{
  running_ = running;
  for (wxWindow *window : {static_cast<wxWindow *>(encrypted_),
                           static_cast<wxWindow *>(destination_),
                           static_cast<wxWindow *>(versions_check_),
                           static_cast<wxWindow *>(start_button_),
                           FindWindow(ID_RESTORE_TREE_FOLDER_BUTTON),
                           FindWindow(ID_RESTORE_TREE_SERVER_BUTTON)})
    window->Enable(!running);
  FindWindow(wxID_CANCEL)
      ->SetLabel(translate(running ? "button_cancel" : "button_close"));
}

void RestoreTreeDialog::on_start(
    wxCommandEvent &) // [RestoreTreeDialog.md#worker]
{
  if (worker_.joinable())
    worker_.join();
  stop_ = false;
  show_running(true);
  state_->SetLabel(translate("restore_tree_starting"));
  worker_ = std::thread(
      [this, from = encrypted_->GetValue().Strip(wxString::both).ToStdWstring(),
       to = std::filesystem::path(destination_->GetPath().ToStdWstring()),
       with_versions = versions_check_->GetValue()] {
        const TreeRestoreResult result = restore_tree::run(
            from, to, with_versions, stop_, [this](const std::wstring &file) {
              if (!closing_)
                CallAfter([this, file] { state_->SetLabel(file); });
            });
        if (!closing_)
          CallAfter([this, result] { show_result(result); });
      });
}

void RestoreTreeDialog::show_result(
    const TreeRestoreResult &result) // [RestoreTreeDialog.md#show_result]
{
  show_running(false);
  if (!result.refusal.empty()) {
    state_->SetLabel(result.refusal);
    return;
  }
  const std::size_t restored = result.decrypted + result.copied;
  state_->SetLabel(translate(
      result.stopped ? "restore_tree_stopped" : "restore_tree_done",
      {count(restored).ToStdWstring(), count(result.existing).ToStdWstring(),
       count(result.failed).ToStdWstring()}));
  if (result.failed == 0)
    return;
  wxString list;
  for (const std::wstring &failure : result.failures)
    list += wxString(failure) + "\n";
  wxMessageBox(wxString(translate("restore_tree_failures",
                                  {count(result.failed).ToStdWstring()})) +
                   "\n\n" + list,
               translate("error"), wxOK | wxICON_WARNING, this);
}

void RestoreTreeDialog::on_close(
    wxCommandEvent &event) // [RestoreTreeDialog.md#close-while-running]
{
  if (!running_) {
    event.Skip();
    return;
  }
  stop_ = true;
  state_->SetLabel(translate("restore_tree_stopping"));
}

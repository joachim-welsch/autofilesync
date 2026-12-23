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
#include <tuple>
#include "EncryptionKeyDialog.h"
#include <filesystem>
#include <wx/clipbrd.h>
#include <wx/filedlg.h>
#include <wx/textdlg.h>
#include <fstream>
#include <sstream>
#include <UtilitiesConfig.h>
import afs_core.encryption_key;
import utilities.filesystem_util;
import utilities.translation;

using namespace AFS_Core;
using translation::translate;

namespace {
constexpr int TEXT_WRAP_WIDTH = 700; // [EncryptionKeyDialog.md#show_key]
constexpr int BORDER = 8;

std::string key_file_text()
{
  return (std::ostringstream()
          << std::ifstream(encryption_key::identity_file()).rdbuf())
      .str();
}
} // namespace

EncryptionKeyDialog::EncryptionKeyDialog(wxWindow *parent,
                                         const wxString &title)
    : wxDialog(parent, wxID_ANY, title)
{
  if (!encryption_key::recipient() && !encryption_key::identity())
    std::ignore = encryption_key::
        create(); // [EncryptionKeyDialog.md#EncryptionKeyDialog]
  wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
  wxStaticText *explanation = new wxStaticText(
      this, wxID_STATIC, translate("encryption_key_explanation"));
  explanation->Wrap(FromDIP(TEXT_WRAP_WIDTH));
  sizer->Add(explanation, 0, wxALL, FromDIP(BORDER));
  key_box_ = new wxTextCtrl(this, ID_ENCRYPTION_KEY_BOX, wxEmptyString,
                            wxDefaultPosition, wxDefaultSize, wxTE_READONLY);
  key_box_->SetMinSize(wxSize(FromDIP(TEXT_WRAP_WIDTH), -1));
  sizer->Add(key_box_, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(BORDER));
  state_text_ = new wxStaticText(this, wxID_STATIC, wxEmptyString);
  sizer->Add(state_text_, 0, wxALL, FromDIP(BORDER));
  wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
  copy_button_ = new wxButton(this, ID_ENCRYPTION_KEY_COPY,
                              translate("encryption_key_copy"));
  save_button_ = new wxButton(this, ID_ENCRYPTION_KEY_SAVE,
                              translate("encryption_key_save"));
  wxButton *adopt_button = new wxButton(this, ID_ENCRYPTION_KEY_ADOPT,
                                        translate("encryption_key_adopt"));
  for (wxButton *button : {copy_button_, save_button_, adopt_button})
    buttons->Add(button, 0, wxRIGHT, FromDIP(BORDER));
  sizer->Add(buttons, 0, wxLEFT | wxBOTTOM, FromDIP(BORDER));
  kept_check_ = new wxCheckBox(this, ID_ENCRYPTION_KEY_KEPT_CHECK,
                               translate("encryption_key_kept"));
  sizer->Add(kept_check_, 0, wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(BORDER));
  sizer->Add(CreateButtonSizer(wxOK | wxCANCEL), 0, wxALIGN_RIGHT | wxALL,
             FromDIP(BORDER));
  copy_button_->Bind(wxEVT_BUTTON, &EncryptionKeyDialog::on_copy, this);
  save_button_->Bind(wxEVT_BUTTON, &EncryptionKeyDialog::on_save, this);
  adopt_button->Bind(wxEVT_BUTTON, &EncryptionKeyDialog::on_adopt, this);
  Bind(wxEVT_UPDATE_UI, &EncryptionKeyDialog::on_update_ok, this, wxID_OK);
  show_key();
  SetSizerAndFit(sizer);
  Centre();
}

void EncryptionKeyDialog::show_key() // [EncryptionKeyDialog.md#show_key]
{
  const std::optional<std::string> identity = encryption_key::identity();
  key_box_->SetValue(identity ? wxString::FromUTF8(*identity) : wxString());
  state_text_->SetLabel(
      identity ? wxString()
               : wxString(translate(encryption_key::recipient()
                                        ? "encryption_key_secret_missing"
                                        : "encryption_key_none")));
  state_text_->Wrap(FromDIP(TEXT_WRAP_WIDTH));
  for (wxWindow *window : {static_cast<wxWindow *>(copy_button_),
                           static_cast<wxWindow *>(save_button_),
                           static_cast<wxWindow *>(kept_check_)})
    window->Enable(identity.has_value());
  Layout();
}

void EncryptionKeyDialog::on_update_ok(
    wxUpdateUIEvent &event) // [EncryptionKeyDialog.md#kept]
{
  event.Enable(kept_check_->GetValue() || !kept_check_->IsEnabled());
}

void EncryptionKeyDialog::on_copy(wxCommandEvent &)
{
  if (!wxTheClipboard->Open())
    return;
  wxTheClipboard->SetData(new wxTextDataObject(key_box_->GetValue()));
  wxTheClipboard->Flush();
  wxTheClipboard->Close();
}

void EncryptionKeyDialog::on_save(wxCommandEvent &)
{
  wxFileDialog dialog(this, translate("encryption_key_save"), wxEmptyString,
                      "autofilesync-age-key.txt", "*.txt",
                      wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (dialog.ShowModal() != wxID_OK)
    return;
  if (!fsu::write_private_file(
          std::filesystem::path(dialog.GetPath().ToStdWstring()),
          key_file_text()))
    wxMessageBox(wxString(translate("encryption_key_not_writable")) +
                     dialog.GetPath(),
                 translate("error"), wxOK | wxICON_ERROR, this);
}

void EncryptionKeyDialog::on_adopt(
    wxCommandEvent &) // [EncryptionKeyDialog.md#on_adopt]
{
  wxTextEntryDialog entry(this, translate("encryption_key_adopt_prompt"),
                          translate("encryption_key_adopt"));
  if (entry.ShowModal() != wxID_OK)
    return;
  if (!encryption_key::adopt(std::string(entry.GetValue().utf8_str())))
    wxMessageBox(translate("encryption_key_invalid"), translate("error"),
                 wxOK | wxICON_ERROR, this);
  show_key();
}

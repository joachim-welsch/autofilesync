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
#include "SshAccountDialog.h"
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <UtilitiesConfig.h>
import afs_desktop.utilwx;
import afs_core.ssh_account;
import afs_core.ssh_host_key_verification;
import afs_core.ssh_login;
import afs_core.config;
import utilities.translation;
import utilities.str_util;

using namespace AFS_Core;

void SshAccountDialog::bind_events()
{
  Bind(wxEVT_UPDATE_UI, &SshAccountDialog::on_update_ok_button, this, wxID_OK);
  Bind(wxEVT_BUTTON, &SshAccountDialog::on_choose_key_file, this,
       ID_SSH_KEY_FILE_BUTTON);
  Bind(wxEVT_TEXT, &SshAccountDialog::on_key_file_changed, this,
       ID_SSH_KEY_FILE_BOX);
}

constexpr int LABEL_WIDTH =
    120; // [SshAccountDialog.md#key-file] wide enough for the longest label in every language
constexpr int HINT_WIDTH = 420;

SshAccountDialog::SshAccountDialog(SshAccount *ssh_account, wxWindow *parent,
                                   wxWindowID id, const wxString &title,
                                   const wxPoint &pos, const wxSize &size,
                                   long style, const wxString &name)
    : wxDialog(parent, id, title, pos, size, style, name)
{
  bind_events();
  wxBoxSizer *main_sizer = new wxBoxSizer(wxVERTICAL);
  main_sizer->AddStretchSpacer()->SetMinSize(FromDIP(wxSize(400, 10)));

  wxBoxSizer *name_sizer = new wxBoxSizer(wxHORIZONTAL);
  wxStaticText *name_label =
      new wxStaticText(this, wxID_STATIC, utilwx::field_label("name"));
  name_label->SetMinSize(
      wxSize(FromDIP(LABEL_WIDTH), name_label->GetMinSize().y));
  name_sizer->Add(name_label, 0, wxALIGN_CENTER_VERTICAL);
  name_box_ = new wxTextCtrl(this, ID_SSH_NAME_BOX);
  name_sizer->Add(name_box_, 1);
  main_sizer->Add(name_sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP | wxBOTTOM,
                  5);

  wxBoxSizer *host_sizer = new wxBoxSizer(wxHORIZONTAL);
  wxStaticText *host_label =
      new wxStaticText(this, wxID_STATIC, utilwx::field_label("host"));
  host_label->SetMinSize(
      wxSize(FromDIP(LABEL_WIDTH), host_label->GetMinSize().y));
  host_sizer->Add(host_label, 0, wxALIGN_CENTER_VERTICAL);
  host_box_ = new wxTextCtrl(this, ID_SSH_HOST_BOX);
  host_sizer->Add(host_box_, 1);
  host_sizer->Add(
      new wxStaticText(this, wxID_STATIC, utilwx::field_label("port")), 0,
      wxALIGN_CENTER_VERTICAL | wxLEFT, 8); // [SshAccountDialog.md#port]
  port_box_ =
      new wxSpinCtrl(this, ID_SSH_PORT_BOX, "22", wxDefaultPosition,
                     wxSize(FromDIP(90), -1), wxSP_ARROW_KEYS, 1, 65535, 22);
  host_sizer->Add(port_box_, 0, wxLEFT, 4);
  main_sizer->Add(host_sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);

  wxBoxSizer *user_sizer = new wxBoxSizer(wxHORIZONTAL);
  wxStaticText *user_label =
      new wxStaticText(this, wxID_STATIC, utilwx::field_label("user"));
  user_label->SetMinSize(
      wxSize(FromDIP(LABEL_WIDTH), user_label->GetMinSize().y));
  user_sizer->Add(user_label, 0, wxALIGN_CENTER_VERTICAL);
  user_box_ = new wxTextCtrl(this, ID_SSH_USER_BOX);
  user_sizer->Add(user_box_, 1);
  main_sizer->Add(user_sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);

  wxBoxSizer *password_sizer = new wxBoxSizer(wxHORIZONTAL);
  password_label_ =
      new wxStaticText(this, wxID_STATIC, utilwx::field_label("password"));
  password_label_->SetMinSize(
      wxSize(FromDIP(LABEL_WIDTH), password_label_->GetMinSize().y));
  password_sizer->Add(password_label_, 0, wxALIGN_CENTER_VERTICAL);
  password_box_ =
      new wxTextCtrl(this, ID_SSH_PASSWORD_BOX, wxEmptyString,
                     wxDefaultPosition, wxDefaultSize, wxTE_PASSWORD);
  password_sizer->Add(password_box_, 1);
  main_sizer->Add(password_sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);

  wxBoxSizer *key_file_sizer =
      new wxBoxSizer(wxHORIZONTAL); // [SshAccountDialog.md#key-file]
  wxStaticText *key_file_label =
      new wxStaticText(this, wxID_STATIC, utilwx::field_label("ssh_key_file"));
  key_file_label->SetMinSize(
      wxSize(FromDIP(LABEL_WIDTH), key_file_label->GetMinSize().y));
  key_file_sizer->Add(key_file_label, 0, wxALIGN_CENTER_VERTICAL);
  key_file_box_ = new wxTextCtrl(this, ID_SSH_KEY_FILE_BOX);
  key_file_sizer->Add(key_file_box_, 1);
  key_file_sizer->Add(new wxButton(this, ID_SSH_KEY_FILE_BUTTON,
                                   translation::translate("button_choose")),
                      0, wxLEFT, 4);
  main_sizer->Add(key_file_sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);
  wxStaticText *key_file_hint = new wxStaticText(
      this, wxID_STATIC, translation::translate("ssh_key_file_hint"));
  key_file_hint->Wrap(FromDIP(HINT_WIDTH));
  main_sizer->Add(key_file_hint, 0, wxLEFT | wxRIGHT | wxBOTTOM, 5);

  wxSizer *button_sizer = CreateButtonSizer(wxOK | wxCANCEL);
  main_sizer->Add(button_sizer, 0, wxALIGN_RIGHT | wxBOTTOM | wxRIGHT, 5);

  SetSizer(main_sizer);
  SetMinSize(FromDIP(wxSize(460, 180)));
  Fit();
  Centre();

  if (ssh_account != nullptr)
    set_data(*ssh_account);
}

SshAccountDialog::~SshAccountDialog() {}

static wxString password_from_account(
    const std::string &stored) // [SshAccountDialog.md#password_from_account]
{
  const wxString password = wxString::FromUTF8(stored);
  return password.IsEmpty() && !stored.empty() ? wxString::FromUTF8(stored)
                                               : password;
}

void SshAccountDialog::set_data(const SshAccount &account)
{
  name_ =
      wxString::FromUTF8(account.name()); // [SshAccountDialog.md#utf8-fields]
  user_ = wxString::FromUTF8(account.user());
  host_ = wxString::FromUTF8(account.host());
  port_ = account.port();
  password_ = password_from_account(account.password());
  key_file_ = wxString::FromUTF8(account.key_file());
  host_key_ = account.host_key();
}

void SshAccountDialog::save_data(SshAccount &account)
{
  account.set_name(
      std::string(name_.ToUTF8())); // [SshAccountDialog.md#utf8-on-the-wire]
  account.set_user(std::string(user_.ToUTF8()));
  account.set_host(std::string(host_.ToUTF8()));
  account.set_port(static_cast<uint16_t>(port_));
  account.set_password(std::string(password_.ToUTF8()));
  account.set_key_file(std::string(key_file_.ToUTF8()));
  account.set_host_key(host_key_);
}

bool SshAccountDialog::TransferDataToWindow()
{
  name_box_->SetValue(name_);
  user_box_->SetValue(user_);
  host_box_->SetValue(host_);
  port_box_->SetValue(port_);
  password_box_->SetValue(password_);
  key_file_box_->SetValue(key_file_);
  return true;
}

bool SshAccountDialog::TransferDataFromWindow()
{
  name_ = name_box_->GetValue();
  user_ = user_box_->GetValue();
  host_ = host_box_->GetValue();
  port_ = port_box_->GetValue();
  password_ = password_box_->GetValue();
  key_file_ = key_file_box_->GetValue().Strip(wxString::both);
  return true;
}

std::optional<wxString> validate_ssh_account_name(const wxString &name)
{
  if (name.length() < 2)
    return wxString(translation::translate("ssh_name_too_short"));
  if (name.Contains(":")) // [SshAccountDialog.md#colon-first]
    return wxString(translation::translate("ssh_name_colon"));
  for (const wxChar c : name) {
    if (!wxIsalnum(c) && c != '_' && c != '-')
      return wxString(translation::translate("ssh_name_characters"));
  }
  return std::nullopt;
}

bool SshAccountDialog::Validate()
{
  wxString name = name_box_->GetValue();

  if (auto err = validate_ssh_account_name(name)) {
    wxMessageBox(*err, translation::translate("validation_error"),
                 wxOK | wxICON_WARNING, this);
    name_box_->SetFocus();
    return false;
  }

  if (name != name_ &&
      Config::instance().find_ssh_account_by_name(std::string(name.ToUTF8())) !=
          std::
              nullopt) { // [SshAccountDialog.md#name-compared-against-original]
    wxMessageBox(
        translation::translate("ssh_account_exists", {name.ToStdWstring()}),
        translation::translate("validation_error"), wxOK | wxICON_WARNING,
        this);
    name_box_->SetFocus();
    return false;
  }

  if (host_box_->GetValue().IsEmpty()) {
    wxMessageBox(translation::translate("host_required"),
                 translation::translate("validation_error"),
                 wxOK | wxICON_WARNING, this);
    host_box_->SetFocus();
    return false;
  }
  if (user_box_->GetValue().IsEmpty()) {
    wxMessageBox(translation::translate("user_required"),
                 translation::translate("validation_error"),
                 wxOK | wxICON_WARNING, this);
    user_box_->SetFocus();
    return false;
  }
  return key_file_usable() && host_key_confirmed();
}

bool SshAccountDialog::key_file_usable() // [SshAccountDialog.md#key-file]
{
  SshAccount probe;
  probe.set_key_file(
      std::string(key_file_box_->GetValue().Strip(wxString::both).ToUTF8()));
  probe.set_password(std::string(password_box_->GetValue().ToUTF8()));
  const std::optional<std::string> refusal = [&] {
    wxBusyCursor wait;
    return ssh_login::key_file_refusal(probe);
  }();
  if (!refusal)
    return true;
  wxMessageBox(translation::translate(refusal->c_str()),
               translation::translate("validation_error"),
               wxOK | wxICON_WARNING, this);
  (*refusal == "ssh_key_passphrase_wrong" ? password_box_ : key_file_box_)
      ->SetFocus();
  return false;
}

wxString
SshAccountDialog::key_file_dir() const // [SshAccountDialog.md#key-file]
{
  const wxString chosen = wxFileName(key_file_box_->GetValue()).GetPath();
  const wxString usual = wxFileName(wxGetHomeDir(), ".ssh").GetFullPath();
  return wxDirExists(chosen)  ? chosen
         : wxDirExists(usual) ? usual
                              : wxGetHomeDir();
}

void SshAccountDialog::on_choose_key_file(
    wxCommandEvent &) // [SshAccountDialog.md#key-file]
{
  wxFileDialog dialog(this, translation::translate("ssh_key_file_choose"),
                      key_file_dir(), wxEmptyString,
                      wxFileSelectorDefaultWildcardStr,
                      wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_SHOW_HIDDEN);
  if (dialog.ShowModal() == wxID_OK)
    key_file_box_->SetValue(dialog.GetPath());
}

void SshAccountDialog::on_key_file_changed(
    wxCommandEvent &) // [SshAccountDialog.md#key-file]
{
  const wxString label = utilwx::field_label(
      key_file_box_->IsEmpty() ? "password" : "ssh_key_passphrase");
  if (password_label_->GetLabel() != label)
    password_label_->SetLabel(label);
}

bool SshAccountDialog::
    host_key_confirmed() // [SshAccountDialog.md#host-key-confirmation]
{
  const wxString host = host_box_->GetValue();
  const auto port = static_cast<uint16_t>(port_box_->GetValue());
  if (!host_key_.empty() && host == host_ && port == port_)
    return true;
  SshAccount probe;
  probe.set_host(std::string(host.ToUTF8()));
  probe.set_port(port);
  std::string error;
  const std::optional<std::string> presented = [&] {
    wxBusyCursor wait;
    return fetch_ssh_host_key(probe, error);
  }();
  const wxString caption = translation::translate("ssh_host_identity");
  if (!presented)
    return utilwx::confirm(
        this,
        translation::translate(
            "ssh_host_unreachable_save_anyway",
            {host.ToStdWstring(), util::string_to_wstring(error)}),
        caption, translation::translate("button_save_anyway"));
  if (*presented == host_key_)
    return true;
  const wxString fingerprint =
      wxString::FromUTF8(host_key_fingerprint(*presented));
  const char *question =
      host_key_.empty() ? "ssh_host_key_new" : "ssh_host_key_changed_confirm";
  if (!utilwx::confirm(
          this,
          translation::translate(
              question, {host.ToStdWstring(), fingerprint.ToStdWstring()}),
          caption, translation::translate("button_trust")))
    return false;
  host_key_ = *presented;
  return true;
}

void SshAccountDialog::on_update_ok_button(wxUpdateUIEvent &event)
{
  event.Enable(!host_box_->GetValue().IsEmpty() &&
               !user_box_->GetValue().IsEmpty());
}

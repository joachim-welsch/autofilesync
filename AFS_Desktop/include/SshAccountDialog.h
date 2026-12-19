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

#include <wx/wxprec.h>

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif
#include <optional>
#include <string>
#include <wx/spinctrl.h>
#include <cstdint>
import afs_core.ssh_account;

using namespace AFS_Core;

std::optional<wxString> validate_ssh_account_name(const wxString& name);  // [SshAccountDialog.md#validate_ssh_account_name]

class SshAccountDialog : public wxDialog {
public:
    SshAccountDialog(SshAccount* ssh_account,
        wxWindow* parent, wxWindowID id,
        const wxString& title,
        const wxPoint& pos = wxDefaultPosition,
        const wxSize& size = wxDefaultSize,
        long style = wxDEFAULT_DIALOG_STYLE,
        const wxString& name = wxASCII_STR(wxDialogNameStr));
    virtual ~SshAccountDialog();

    wxString name() const { return name_; }
    wxString user() const { return user_; }
    wxString host() const { return host_; }
    wxString password() const { return password_; }

    void save_data(SshAccount& account);

private:
    bool TransferDataToWindow() override;
    bool TransferDataFromWindow() override;
    bool Validate() override;

    void on_update_ok_button(wxUpdateUIEvent& event);
    void on_choose_key_file(wxCommandEvent& event);  // [SshAccountDialog.md#key-file]
    void on_key_file_changed(wxCommandEvent& event);  // [SshAccountDialog.md#key-file]
    wxString key_file_dir() const;
    bool key_file_usable();  // [SshAccountDialog.md#key-file]
    void set_data(const SshAccount& account);
    bool host_key_confirmed();  // [SshAccountDialog.md#host-key-confirmation]

    wxString name_;
    wxString user_;
    wxString host_;
    int port_ = 22;
    wxString password_;
    wxString key_file_;  // [SshAccountDialog.md#key-file]
    std::string host_key_;  // [SshAccountDialog.md#host-key-confirmation]

    wxTextCtrl* name_box_ = nullptr;
    wxTextCtrl* user_box_ = nullptr;
    wxTextCtrl* host_box_ = nullptr;
    wxSpinCtrl* port_box_ = nullptr;
    wxTextCtrl* password_box_ = nullptr;
    wxStaticText* password_label_ = nullptr;
    wxTextCtrl* key_file_box_ = nullptr;

    DECLARE_EVENT_TABLE()
};

enum {
    ID_SSH_NAME_BOX = wxID_HIGHEST + 100,
    ID_SSH_USER_BOX,
    ID_SSH_HOST_BOX,
    ID_SSH_PASSWORD_BOX,
    ID_SSH_PORT_BOX,
    ID_SSH_KEY_FILE_BOX,
    ID_SSH_KEY_FILE_BUTTON
};

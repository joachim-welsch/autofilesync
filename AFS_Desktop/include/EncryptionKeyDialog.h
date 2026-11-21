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

class EncryptionKeyDialog : public wxDialog {  // [EncryptionKeyDialog.md#EncryptionKeyDialog]
public:
    EncryptionKeyDialog(wxWindow* parent, const wxString& title);
private:
    void show_key();  // [EncryptionKeyDialog.md#show_key]
    void on_copy(wxCommandEvent&);
    void on_save(wxCommandEvent&);
    void on_adopt(wxCommandEvent&);  // [EncryptionKeyDialog.md#on_adopt]
    void on_update_ok(wxUpdateUIEvent& event);  // [EncryptionKeyDialog.md#kept]
    wxStaticText* state_text_ = nullptr;
    wxTextCtrl* key_box_ = nullptr;
    wxButton* copy_button_ = nullptr;
    wxButton* save_button_ = nullptr;
    wxCheckBox* kept_check_ = nullptr;
};

enum {
    ID_ENCRYPTION_KEY_BOX = wxID_HIGHEST + 1,
    ID_ENCRYPTION_KEY_COPY,
    ID_ENCRYPTION_KEY_SAVE,
    ID_ENCRYPTION_KEY_ADOPT,
    ID_ENCRYPTION_KEY_KEPT_CHECK
};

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

#include <filesystem>
#include <string>
#include <type_traits>
#include <wx/utils.h>
#include <wx/msgdlg.h>
#include <UtilitiesConfig.h>
#include <initializer_list>
#include <optional>
#include <span>
#include <cstdint>
import afs_core.ssh_account;
import utilities.translation;

namespace utilwx {

inline bool confirm(wxWindow* parent, const wxString& question, const wxString& caption, const wxString& action)  // [utilwx.md#confirm]
{
    wxMessageDialog dialog(parent, question, caption, wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION);
    dialog.SetYesNoLabels(action, wxString(Utilities::translation::translate("button_cancel")));
    return dialog.ShowModal() == wxID_YES;
}

inline void open_folder(wxWindow* parent, const std::wstring& folder)  // [utilwx.md#open_folder]
{
    std::error_code ignored;
    if (!std::filesystem::is_directory(folder, ignored) || !wxLaunchDefaultApplication(folder))
        wxMessageBox(Utilities::translation::translate("folder_not_found", {folder}), Utilities::translation::translate("error"), wxOK | wxICON_ERROR, parent);
}

inline wxString place_of(const AFS_Core::SshAccount& account)  // [utilwx.md#place_of]
{
    if (account.google_drive())
        return "Google Drive";
    if (account.one_drive())
        return "OneDrive";
    if (account.dropbox())
        return "Dropbox";
    if (account.s3())
        return "S3 " + wxString::FromUTF8(account.url());
    return wxString::FromUTF8(account.webdav() ? account.url() : account.host());
}

inline wxString field_label(const char* msgid)  // [utilwx.md#field_label]
{
    return Utilities::translation::translate(msgid) + Utilities::translation::translate("label_colon");
}

template <typename E>
constexpr auto tul(E e) noexcept
{
    return static_cast<std::underlying_type_t<E>>(e);
}

}

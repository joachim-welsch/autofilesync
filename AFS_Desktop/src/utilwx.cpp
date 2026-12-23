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
module;
#include <UtilitiesConfig.h>
#include <filesystem>
#include <string>
#include <system_error>
#include <type_traits>
#include <wx/string.h>
#include <wx/utils.h>
#include <wx/msgdlg.h>
module afs_desktop.utilwx;
import utilities.translation;
using namespace AFS_Core;

using Utilities::translation::translate;

namespace utilwx {

bool confirm(wxWindow *parent, const wxString &question,
             const wxString &caption, const wxString &action)
{
  wxMessageDialog dialog(parent, question, caption,
                         wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION);
  dialog.SetYesNoLabels(action, wxString(translate("button_cancel")));
  return dialog.ShowModal() == wxID_YES;
}

void open_folder(wxWindow *parent, const std::wstring &folder)
{
  std::error_code ignored;
  if (!std::filesystem::is_directory(folder, ignored) ||
      !wxLaunchDefaultApplication(folder))
    wxMessageBox(translate("folder_not_found", {folder}), translate("error"),
                 wxOK | wxICON_ERROR, parent);
}

wxString place_of(const AFS_Core::SshAccount &account)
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

wxString field_label(const char *msgid)
{
  return translate(msgid) + translate("label_colon");
}

} // namespace utilwx

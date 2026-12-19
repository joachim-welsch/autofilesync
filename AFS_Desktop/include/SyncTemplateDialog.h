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

#include <wx/filepicker.h>
#include <optional>
#include <cstdint>
#include <string>
#include <chrono>
#include <set>
#include <vector>
#include <memory>
import afs_core.sync_item;

enum class SyncTemplate { Backup, Mirror, BothWays };  // [SyncTemplateDialog.md#templates]

std::optional<AFS_Core::SyncItem> sync_template_item(SyncTemplate which, const wxString& source, const wxString& target);  // [SyncTemplateDialog.md#sync_template_item]

class SyncTemplateDialog : public wxDialog {  // [SyncTemplateDialog.md#SyncTemplateDialog]
public:
    SyncTemplateDialog(wxWindow* parent, const wxString& title);
    bool created() const { return created_; }
private:
    void on_ok(wxCommandEvent& event);
    wxRadioBox* templates_ = nullptr;
    wxDirPickerCtrl* source_ = nullptr;
    wxDirPickerCtrl* target_ = nullptr;
    bool created_ = false;
};

enum {
    ID_SYNC_TEMPLATE_RADIO = wxID_HIGHEST + 360,
    ID_SYNC_TEMPLATE_SOURCE,
    ID_SYNC_TEMPLATE_TARGET
};

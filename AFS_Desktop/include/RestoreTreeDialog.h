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
#include <atomic>
#include <thread>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
import afs_core.restore_tree;

class RestoreTreeDialog : public wxDialog {  // [RestoreTreeDialog.md#RestoreTreeDialog]
public:
    RestoreTreeDialog(wxWindow* parent, const wxString& title);
    ~RestoreTreeDialog() override;
    bool running() const { return running_; }
private:
    void add_encrypted_targets();  // [RestoreTreeDialog.md#encrypted-targets]
    void on_choose_folder(wxCommandEvent&);
    void on_choose_server(wxCommandEvent&);
    void on_start(wxCommandEvent&);
    void on_close(wxCommandEvent& event);  // [RestoreTreeDialog.md#close-while-running]
    void show_running(bool running);
    void show_result(const AFS_Core::TreeRestoreResult& result);  // [RestoreTreeDialog.md#show_result]
    wxComboBox* encrypted_ = nullptr;
    wxDirPickerCtrl* destination_ = nullptr;
    wxCheckBox* versions_check_ = nullptr;
    wxStaticText* state_ = nullptr;
    wxButton* start_button_ = nullptr;
    std::atomic<bool> stop_{false};
    std::atomic<bool> closing_{false};  // [RestoreTreeDialog.md#worker]
    bool running_ = false;
    std::thread worker_;  // [RestoreTreeDialog.md#worker]
};

enum {
    ID_RESTORE_TREE_ENCRYPTED = wxID_HIGHEST + 380,
    ID_RESTORE_TREE_FOLDER_BUTTON,
    ID_RESTORE_TREE_SERVER_BUTTON,
    ID_RESTORE_TREE_DESTINATION,
    ID_RESTORE_TREE_VERSIONS_CHECK,
    ID_RESTORE_TREE_STATE,
    ID_RESTORE_TREE_START
};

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
#include "wx/spinctrl.h"
#endif
#include <wx/notebook.h>

#include <array>
#include <cstdint>
#include <string>
#include <chrono>
#include <set>
#include <vector>
#include <memory>
#include <optional>
import afs_core.sync_item;

using namespace AFS_Core;

constexpr int HINT_WRAP_WIDTH = 640;  // [SyncItemDialog.md#two-way-hint]

class SyncItemDialog: public wxDialog {
public:
	SyncItemDialog(SyncItem* sync_item, 
        wxWindow* parent, wxWindowID id,
        const wxString& title,
        const wxPoint& pos = wxDefaultPosition,
        const wxSize& size = wxDefaultSize,
        long style = wxDEFAULT_DIALOG_STYLE,
        const wxString& name = wxASCII_STR(wxDialogNameStr));
    virtual ~SyncItemDialog();

    wxString name() const { return name_; }
    wxString type() const { return type_; }
    wxString wildcard() const { return wildcard_; }
    wxString source_dir() const { return source_; }
    wxString target_dir() const { return target_; }
    bool del_source_after() const { return del_source_after_; }
    bool two_way_sync() const { return two_way_sync_; }
    bool copy_when_target_newer() const { return copy_when_target_newer_; }
    bool father_son_principle() const { return father_son_principle_; }
    bool backup_proof() const { return backup_proof_; }
    bool sync_empty_files() const { return sync_empty_files_; }
    bool warn_if_unreachable() const { return warn_if_unreachable_; }
    bool track_moves() const { return track_moves_; }
    bool conflict_copies() const { return conflict_copies_; }
    bool watch_changes() const { return watch_changes_; }
    bool enabled() const { return enabled_; }
    void save_data(SyncItem& si);

private:
    void event_bindings();
    void update_option_locks();
    void on_encrypt_target(wxCommandEvent&);  // [SyncItemDialog.md#encrypt-target]
    void add_generations_limit(wxPanel* page, wxSizer* sizer);  // [SyncItemDialog.md#generations-limit]
    void update_symlink_lock();  // [SyncItemDialog.md#symlink-mode]
    void add_symlink_choice(wxPanel* page, wxSizer* sizer);  // [SyncItemDialog.md#symlink-mode]
    SymlinkMode chosen_symlink_mode() const;
    void choose_symlink_mode(SymlinkMode mode);
    using ButtonHandler = void (SyncItemDialog::*)(wxCommandEvent&);
    void add_field_label(wxWindow* page, wxSizer* fields, const char* msgid);
    wxCheckBox* add_check(wxWindow* parent, wxSizer* sizer, wxWindowID id, const char* msgid);
    wxStaticText* add_hint(wxWindow* parent, wxSizer* sizer, wxWindowID id, const wxString& text);
    wxSizer* add_indented(wxSizer* sizer);
    void offer_follow(bool offered);  // [SyncItemDialog.md#symlink-mode]
    wxRadioButton* add_mode_radio(wxWindow* box, wxSizer* sizer, wxWindowID id, const char* msgid, long style = 0);
    void add_place_button(wxWindow* page, wxSizer* row, wxWindowID id, const char* msgid, ButtonHandler handler);
    void add_name_row(wxPanel* page, wxSizer* fields);
    void add_type_row(wxPanel* page, wxSizer* fields);
    wxTextCtrl* add_place_box(wxPanel* page, wxSizer* sizer, const char* msgid, wxWindowID path_id, wxSizer*& buttons);  // [SyncItemDialog.md#place-boxes]
    void add_source_box(wxPanel* page, wxSizer* sizer);
    void add_target_box(wxPanel* page, wxSizer* sizer);
    wxSizer* create_mode_box(wxPanel* page);  // [SyncItemDialog.md#mode]
    void add_pause_row(wxPanel* page, wxSizer* sizer);
    void add_compare_criteria(wxPanel* page, wxSizer* sizer);
    wxPanel* create_general_page(wxNotebook* notebook);  // [SyncItemDialog.md#pages]
    wxPanel* create_mode_page(wxNotebook* notebook);
    wxPanel* create_selection_page(wxNotebook* notebook);
    wxPanel* create_protection_page(wxNotebook* notebook);
    wxPanel* create_advanced_page(wxNotebook* notebook);
    wxPanel* create_schedule_page(wxNotebook* notebook);  // [SyncItemDialog.md#schedule]
    void set_padded_sizer(wxPanel* page, wxSizer* content);
    void update_mode_lock();  // [SyncItemDialog.md#mode-locks]
    void show_mode_options();  // [SyncItemDialog.md#mode]
    void layout_pages();
    wxSpinCtrl* add_time_spin(wxPanel* page, wxSizer* row, wxWindowID id, int maximum);
    void add_schedule_times(wxPanel* page, wxSizer* sizer);
    void add_schedule_days(wxPanel* page, wxSizer* sizer);
    void enable_schedule();
    void show_schedule();
    void read_schedule();

    bool TransferDataToWindow() override;
    bool TransferDataFromWindow() override;
    bool Validate() override;

    void on_update_ok_button(wxUpdateUIEvent& event);
    void on_pick_source_dir_text(wxCommandEvent& WXUNUSED(event));
    void on_pick_target_dir_text(wxCommandEvent& WXUNUSED(event));
    void on_ssh_source(wxCommandEvent& event);
    void on_ssh_target(wxCommandEvent& event);
    void handle_ssh_button(wxTextCtrl* target_box);
    void on_phone_source(wxCommandEvent& event);  // [SyncItemDialog.md#phone-buttons]
    void on_phone_target(wxCommandEvent& event);
    void handle_phone_button(wxTextCtrl* target_box);
    void on_computer_source(wxCommandEvent& event);  // [SyncItemDialog.md#computer-buttons]
    void on_computer_target(wxCommandEvent& event);
    void handle_computer_button(wxTextCtrl* target_box);
    void on_cloud_target(wxCommandEvent& event);  // [SyncItemDialog.md#cloud-button]
    void set_data(const SyncItem& si);
    SyncItemType act_sync_item_type(wxChoice* type_choice);
    
    wxString name_;
    wxString type_ = sync_item_type_to_str(SyncItemType::File); // must match an entry of the type choice, which is translated
    wxString wildcard_ = "*.*";
    wxString exclusions_; // one wildcard pattern per line, converted to/from Exclusions in save_data()/set_data()
    wxString source_;
    wxString target_;
    wxString volume_name_source_;
    wxString volume_name_target_;
    bool     enabled_ = true;
    bool     del_source_after_ = false;
    bool     two_way_sync_ = false;
    bool     copy_when_target_newer_ = false;
    bool     father_son_principle_ = false;
    bool     delete_in_target_ = false;
    bool     backup_proof_ = false;
    bool     sync_empty_files_ = false;
    bool     warn_if_unreachable_ = true;
    bool     track_moves_ = false;
    bool     conflict_copies_ = true;
    bool     watch_changes_ = true;  // [SyncItem.md#watch_changes_] on for a new item
    SymlinkMode symlink_mode_ = SymlinkMode::FileContent;  // [SyncItem.md#symlink_mode_]
    bool     compare_date_ = true;
    bool     compare_size_ = false;
    bool     compare_content_ = false;
    uint16_t sync_cycle_ = 1;
    uint16_t max_generations_ = 0;  // [SyncItemDialog.md#generations-limit]
    bool     encrypt_target_ = false;  // [SyncItemDialog.md#encrypt-target]
    Schedule schedule_;  // [SyncItemDialog.md#schedule]
    uint32_t max_file_mb_ = 0;  // [SyncItemDialog.md#size-filter]
    uint16_t time_tolerance_seconds_ = DEFAULT_TIME_TOLERANCE_SECONDS;
    
    wxTextCtrl* name_box_ = nullptr;
    wxChoice* type_choice_ = nullptr;
    wxTextCtrl* wildcard_box_ = nullptr;
    wxTextCtrl* exclusions_box_ = nullptr;
    wxTextCtrl* source_dir_box_ = nullptr;
    wxTextCtrl* target_dir_box_ = nullptr;
    wxCheckBox* enabled_check_ = nullptr;
    wxRadioButton* mode_backup_radio_ = nullptr;  // [SyncItemDialog.md#mode]
    wxRadioButton* mode_two_way_radio_ = nullptr;
    wxRadioButton* mode_move_radio_ = nullptr;
    wxStaticText* mode_lock_hint_ = nullptr;  // [SyncItemDialog.md#mode-locks]
    wxStaticText* encrypt_lock_hint_ = nullptr;
    wxNotebook* notebook_ = nullptr;
    wxCheckBox* compare_date_check_ = nullptr;
    wxCheckBox* compare_size_check_ = nullptr;
    wxCheckBox* copy_when_target_newer_check_ = nullptr;
    wxCheckBox* compare_content_check_ = nullptr;
    wxCheckBox* father_son_principle_check_ = nullptr;
    wxCheckBox* delete_in_target_check_ = nullptr;
    wxCheckBox* backup_proof_check_ = nullptr;
    wxCheckBox* sync_empty_files_check_ = nullptr;
    wxCheckBox* warn_if_unreachable_check_ = nullptr;
    wxCheckBox* track_moves_check_ = nullptr;
    wxCheckBox* conflict_copies_check_ = nullptr;
    wxCheckBox* watch_changes_check_ = nullptr;
    wxStaticText* two_way_hint_ = nullptr;  // [SyncItemDialog.md#two-way-hint]
    wxCheckBox* encrypt_target_check_ = nullptr;
    wxSpinCtrl* max_file_mb_spin_ = nullptr;  // [SyncItemDialog.md#size-filter]
    wxCheckBox* schedule_limited_check_ = nullptr;  // [SyncItemDialog.md#schedule]
    wxSpinCtrl* schedule_from_hour_ = nullptr;
    wxSpinCtrl* schedule_from_minute_ = nullptr;
    wxSpinCtrl* schedule_until_hour_ = nullptr;
    wxSpinCtrl* schedule_until_minute_ = nullptr;
    std::array<wxCheckBox*, Schedule::DAYS_PER_WEEK> schedule_day_checks_{};
    wxStaticText* encrypt_hint_ = nullptr;  // [SyncItemDialog.md#encrypt-target]
    wxChoice* symlink_mode_choice_ = nullptr;  // [SyncItemDialog.md#symlink-mode]
    wxStaticText* symlink_hint_ = nullptr;
    wxSpinCtrl* sync_cycle_spin_ = nullptr;
    wxStaticText* max_generations_label_ = nullptr;
    wxSpinCtrl* max_generations_spin_ = nullptr;
    wxSpinCtrl* time_tolerance_spin_ = nullptr;

    DECLARE_EVENT_TABLE()
};

enum {
    ID_NAME_BOX = wxID_HIGHEST + 1,
    ID_TYPE_CHOICE,
    ID_WILDCARD_BOX,
    ID_EXCLUSIONS_BOX,
    ID_SOURCE_DIR_BOX,
    ID_TARGET_DIR_BOX,
    ID_BTN_PICK_SOURCE_DIR,
    ID_BTN_PICK_TARGET_DIR,
    ID_BTN_SSH_SOURCE,
    ID_BTN_SSH_TARGET,
    ID_BTN_PHONE_SOURCE,
    ID_BTN_PHONE_TARGET,
    ID_BTN_COMPUTER_SOURCE,
    ID_BTN_COMPUTER_TARGET,
    ID_BTN_CLOUD_TARGET,
    ID_ENABLED_CHECK,
    ID_MODE_BACKUP_RADIO,
    ID_MODE_TWO_WAY_RADIO,
    ID_MODE_MOVE_RADIO,
    ID_MODE_LOCK_HINT,
    ID_ENCRYPT_LOCK_HINT,
    ID_COMPARE_DATE_CHECK,
    ID_COMPARE_SIZE_CHECK,
    ID_CPY_WHEN_TARGET_NEWER_CHECK,
    ID_COMPARE_CONTENT_CHECK,
    ID_FATHER_SON_PRINCIPLE_CHECK,
    ID_DELETE_IN_TARGET_CHECK,
    ID_BACKUP_PROOF_CHECK,
    ID_SYNC_EMPTY_FILES_CHECK,
    ID_WARN_IF_UNREACHABLE_CHECK,
    ID_TRACK_MOVES_CHECK,
    ID_CONFLICT_COPIES_CHECK,
    ID_WATCH_CHANGES_CHECK,
    ID_TWO_WAY_HINT,
    ID_SYMLINK_MODE_CHOICE,
    ID_SYMLINK_HINT,
    ID_SYNC_CYCLE_SPIN,
    ID_MAX_GENERATIONS_SPIN,
    ID_ENCRYPT_TARGET_CHECK,
    ID_ENCRYPT_HINT,
    ID_MAX_FILE_MB_SPIN,
    ID_SCHEDULE_LIMITED_CHECK,
    ID_SCHEDULE_FROM_HOUR,
    ID_SCHEDULE_FROM_MINUTE,
    ID_SCHEDULE_UNTIL_HOUR,
    ID_SCHEDULE_UNTIL_MINUTE,
    ID_SCHEDULE_DAY_FIRST,
    ID_SCHEDULE_DAY_LAST = ID_SCHEDULE_DAY_FIRST + 6,
    ID_TIME_TOLERANCE_SPIN
};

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
#include "SettingsDialog.h"
#include <filesystem>
#include <wx/dirdlg.h>
#include <algorithm>
#include <UtilitiesConfig.h>
import afs_core.config;
import afs_core.languages;
import afs_core.parallel_sync;
import utilities.recycle_bin;
import utilities.translation;

using namespace AFS_Core;

namespace {
constexpr int MAX_TRANSFER_LIMIT_KB =
    1000000; // [SettingsDialog.md#transfer_limit]
constexpr int MAX_RECYCLE_BIN_DAYS =
    3650; // [SettingsDialog.md#recycle_bin_days]
constexpr int WORKERS_INDENT = 20;
constexpr unsigned FIRST_WORKER_ENTRY =
    parallel_sync::MIN_WORKERS; // [SettingsDialog.md#worker_index]

int worker_index(unsigned workers) // [SettingsDialog.md#worker_index]
{
  if (workers == 0)
    return 0;
  return static_cast<int>(std::clamp(workers, FIRST_WORKER_ENTRY,
                                     parallel_sync::max_workers()) -
                          FIRST_WORKER_ENTRY) +
         1;
}

uint16_t workers_at(int index)
{
  return index <= 0 ? 0
                    : static_cast<uint16_t>(static_cast<unsigned>(index - 1) +
                                            FIRST_WORKER_ENTRY);
}

int language_index(
    const std::string &code) // [SettingsDialog.md#language_index]
{
  const auto &languages = languages::LANGUAGES;
  const auto found =
      std::ranges::find(languages, code, &translation::Language::code);
  return found == languages.end()
             ? 0
             : static_cast<int>(found - languages.begin()) + 1;
}

std::string language_code(int index)
{
  return index <= 0
             ? std::string()
             : languages::LANGUAGES[static_cast<std::size_t>(index - 1)].code;
}
} // namespace

BEGIN_EVENT_TABLE(SettingsDialog, wxDialog)
END_EVENT_TABLE()

SettingsDialog::SettingsDialog(wxWindow *parent, wxWindowID id,
                               const wxString &title, const wxPoint &pos,
                               const wxSize &size, long style,
                               const wxString &name)
    : wxDialog(parent, id, title, pos, size, style, name)
{
  wxBoxSizer *main_sizer = new wxBoxSizer(wxVERTICAL);
  main_sizer->AddStretchSpacer()->SetMinSize(FromDIP(wxSize(20, 10)));
  add_language_choice(main_sizer);

  wxBoxSizer *start_autostart_sizer = new wxBoxSizer(wxHORIZONTAL);
  auto_start_check_ = new wxCheckBox(
      this, wxID_ANY, translation::translate("settings_autostart"));
  start_autostart_sizer->Add(auto_start_check_, 1);
  main_sizer->Add(start_autostart_sizer, 0,
                  wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);

  wxBoxSizer *start_sync_at_start_sizer = new wxBoxSizer(wxHORIZONTAL);
  start_sync_at_start_check_ = new wxCheckBox(
      this, wxID_ANY, translation::translate("settings_sync_at_start"));
  start_sync_at_start_sizer->Add(start_sync_at_start_check_, 1);
  main_sizer->Add(start_sync_at_start_sizer, 0,
                  wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);

  wxBoxSizer *start_minimized_sizer = new wxBoxSizer(wxHORIZONTAL);
  start_minimized_check_ = new wxCheckBox(
      this, wxID_ANY, translation::translate("settings_start_minimized"));
  start_minimized_sizer->Add(start_minimized_check_, 1);
  main_sizer->Add(start_minimized_sizer, 0,
                  wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);

  wxBoxSizer *minimize_instead_of_close_sizer = new wxBoxSizer(wxHORIZONTAL);
  minimize_instead_of_close_check_ = new wxCheckBox(
      this, wxID_ANY,
      translation::translate("settings_minimize_instead_of_close"));
  minimize_instead_of_close_sizer->Add(minimize_instead_of_close_check_, 1);
  main_sizer->Add(minimize_instead_of_close_sizer, 0,
                  wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);

  wxBoxSizer *show_box_sizer = new wxBoxSizer(wxHORIZONTAL);
  wxStaticText *show_box_lable = new wxStaticText(
      this, wxID_STATIC, translation::translate("settings_show_messages"));
  main_sizer->Add(show_box_sizer, 0,
                  wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM | wxTOP, 5);
  show_box_sizer->Add(show_box_lable, 1);
  wxBoxSizer *show_message_box_sizer = new wxBoxSizer(wxHORIZONTAL);
  message_box_error_check_ =
      new wxCheckBox(this, wxID_ANY, translation::translate("error"));
  show_message_box_sizer->Add(message_box_error_check_);
  message_box_warning_check_ =
      new wxCheckBox(this, wxID_ANY, translation::translate("warning"));
  show_message_box_sizer->Add(message_box_warning_check_);
  message_box_info_check_ =
      new wxCheckBox(this, wxID_ANY, translation::translate("info"));
  show_message_box_sizer->Add(message_box_info_check_);
  main_sizer->Add(show_message_box_sizer, 0,
                  wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);

  const wxString delete_modes[] = {
      translation::translate("delete_mode_recycle_bin"),
      translation::translate("delete_mode_permanent")};
  delete_mode_radio_ = new wxRadioBox(
      this, ID_DELETE_MODE_RADIO, translation::translate("delete_mode"),
      wxDefaultPosition, wxDefaultSize, WXSIZEOF(delete_modes), delete_modes, 1,
      wxRA_SPECIFY_COLS);
  delete_mode_radio_->Bind(wxEVT_RADIOBOX,
                           &SettingsDialog::on_delete_mode_changed, this);
  main_sizer->Add(delete_mode_radio_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM,
                  5);

  wxBoxSizer *recycle_bin_sizer = new wxBoxSizer(wxHORIZONTAL);
  wxStaticText *recycle_bin_lable = new wxStaticText(
      this, wxID_STATIC, translation::translate("recycle_bin"));
  recycle_bin_sizer->Add(recycle_bin_lable, 0,
                         wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
  recycle_bin_path_box_ = new wxTextCtrl(this, ID_RECYCLEBIN_PATH_BOX);
  recycle_bin_path_box_->SetMinSize(
      wxSize(FromDIP(250), recycle_bin_path_box_->GetMinSize().y));
  recycle_bin_sizer->Add(recycle_bin_path_box_, 1);
  recycle_bin_path_button_ = new wxButton(
      this, ID_RECYCLEBIN_PATH_BUTTON, translation::translate("button_choose"));
  recycle_bin_sizer->Add(recycle_bin_path_button_,
                         wxSizerFlags().Border(wxLEFT, 2));
  recycle_bin_path_button_->Bind(
      wxEVT_BUTTON, &SettingsDialog::on_pick_recycle_bin_path, this);
  main_sizer->Add(recycle_bin_sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM,
                  5);
  add_recycle_bin_days(main_sizer);
  add_transfer_limit(main_sizer);
  add_parallel_sync(main_sizer);

  wxSizer *button_sizer = CreateButtonSizer(wxOK | wxCANCEL);
  main_sizer->Add(button_sizer, 0, wxALIGN_RIGHT | wxBOTTOM, 5);

  SetSizer(main_sizer);
  SetMinSize(FromDIP(wxSize(250, 150)));
  Fit();
  Centre();
}

SettingsDialog::~SettingsDialog() {}

void SettingsDialog::add_recycle_bin_days(
    wxSizer *sizer) // [SettingsDialog.md#recycle_bin_days]
{
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  recycle_bin_days_label_ = new wxStaticText(
      this, wxID_STATIC, translation::translate("recycle_bin_days"));
  row->Add(recycle_bin_days_label_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
  recycle_bin_days_spin_ = new wxSpinCtrl(
      this, ID_RECYCLEBIN_DAYS_SPIN, wxEmptyString, wxDefaultPosition,
      wxDefaultSize, wxSP_ARROW_KEYS, 0, MAX_RECYCLE_BIN_DAYS, 0);
  row->Add(recycle_bin_days_spin_);
  sizer->Add(row, 0, wxLEFT | wxRIGHT | wxBOTTOM, 5);
}

void SettingsDialog::add_transfer_limit(
    wxSizer *sizer) // [SettingsDialog.md#transfer_limit]
{
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(new wxStaticText(this, wxID_STATIC,
                            translation::translate("transfer_limit")),
           0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
  transfer_limit_spin_ = new wxSpinCtrl(
      this, ID_TRANSFER_LIMIT_SPIN, wxEmptyString, wxDefaultPosition,
      wxDefaultSize, wxSP_ARROW_KEYS, 0, MAX_TRANSFER_LIMIT_KB, 0);
  row->Add(transfer_limit_spin_);
  sizer->Add(row, 0, wxLEFT | wxRIGHT | wxBOTTOM, 5);
}

void SettingsDialog::add_parallel_sync(
    wxSizer *sizer) // [SettingsDialog.md#parallel_sync]
{
  parallel_sync_check_ =
      new wxCheckBox(this, ID_PARALLEL_SYNC_CHECK,
                     translation::translate("settings_parallel_sync"));
  parallel_sync_check_->Bind(wxEVT_CHECKBOX,
                             &SettingsDialog::on_parallel_sync_changed, this);
  sizer->Add(parallel_sync_check_, 0, wxLEFT | wxRIGHT | wxBOTTOM, 5);
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  row->AddSpacer(FromDIP(WORKERS_INDENT));
  worker_threads_label_ = new wxStaticText(
      this, wxID_STATIC, translation::translate("settings_parallel_workers"));
  row->Add(worker_threads_label_, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
  worker_threads_choice_ = new wxChoice(this, ID_WORKER_THREADS_CHOICE);
  worker_threads_choice_->Append(translation::translate(
      "settings_workers_automatic",
      {std::to_wstring(parallel_sync::automatic_workers())}));
  for (unsigned workers = FIRST_WORKER_ENTRY;
       workers <= parallel_sync::max_workers(); ++workers)
    worker_threads_choice_->Append(std::to_wstring(workers));
  row->Add(worker_threads_choice_);
  sizer->Add(row, 0, wxLEFT | wxRIGHT | wxBOTTOM, 5);
}

void SettingsDialog::on_parallel_sync_changed(wxCommandEvent &)
{
  enable_worker_threads();
}

void SettingsDialog::
    enable_worker_threads() // [SettingsDialog.md#parallel_sync]
{
  const bool parallel = parallel_sync_check_->GetValue();
  worker_threads_label_->Enable(parallel);
  worker_threads_choice_->Enable(parallel);
}

void SettingsDialog::add_language_choice(wxSizer *sizer)
{
  wxBoxSizer *language_sizer = new wxBoxSizer(wxHORIZONTAL);
  language_sizer->Add(
      new wxStaticText(this, wxID_STATIC,
                       translation::translate("settings_language")),
      0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 5);
  language_choice_ = new wxChoice(this, ID_LANGUAGE_CHOICE);
  language_choice_->Append(translation::translate("language_system"));
  for (const translation::Language &language : languages::LANGUAGES)
    language_choice_->Append(wxString::FromUTF8(language.name));
  language_sizer->Add(language_choice_, 1);
  sizer->Add(language_sizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);
}

bool SettingsDialog::TransferDataToWindow()
{
  const Settings &s = Config::instance().settings();
  start_minimized_check_->SetValue(s.start_minimized());
  minimize_instead_of_close_check_->SetValue(s.minimize_instead_of_close());
  auto_start_check_->SetValue(s.auto_start());
  start_sync_at_start_check_->SetValue(s.start_sync_at_start());
  message_box_error_check_->SetValue(s.show_errors());
  message_box_warning_check_->SetValue(s.show_warnings());
  message_box_info_check_->SetValue(s.show_infos());
  recycle_bin_path_box_->SetValue(RecycleBin::instance().bin_path().wstring());
  delete_mode_radio_->SetSelection(
      s.delete_mode() == DeleteMode::Permanent ? 1 : 0);
  recycle_bin_days_spin_->SetValue(s.recycle_bin_days());
  transfer_limit_spin_->SetValue(static_cast<int>(s.transfer_limit_kb()));
  language_choice_->SetSelection(language_index(s.language()));
  parallel_sync_check_->SetValue(s.parallel_sync());
  worker_threads_choice_->SetSelection(worker_index(s.worker_threads()));
  enable_recycle_bin_path();
  enable_worker_threads();
  return true;
}

void SettingsDialog::
    enable_recycle_bin_path() // [SettingsDialog.md#enable_recycle_bin_path]
{
  const bool uses_bin = delete_mode_radio_->GetSelection() == 0;
  recycle_bin_path_box_->Enable(uses_bin);
  recycle_bin_path_button_->Enable(uses_bin);
  recycle_bin_days_label_->Enable(uses_bin);
  recycle_bin_days_spin_->Enable(uses_bin);
}

void SettingsDialog::on_delete_mode_changed(wxCommandEvent &)
{
  enable_recycle_bin_path();
}

void SettingsDialog::on_pick_recycle_bin_path(
    wxCommandEvent &) // [SettingsDialog.md#on_pick_recycle_bin_path]
{
  wxString start = recycle_bin_path_box_->GetValue();
  if (start.empty() || !wxDirExists(start))
    start = wxGetHomeDir();
  wxDirDialog dialog(this, translation::translate("choose_recycle_bin_dir"),
                     start, wxDD_DEFAULT_STYLE);
  if (dialog.ShowModal() == wxID_OK)
    recycle_bin_path_box_->SetValue(dialog.GetPath());
}

bool SettingsDialog::TransferDataFromWindow()
{
  bool changed = false;
  Settings &s = Config::instance().settings();
  if (s.start_minimized() != start_minimized_check_->GetValue()) {
    s.start_minimized(start_minimized_check_->GetValue());
    changed = true;
  }
  if (s.minimize_instead_of_close() !=
      minimize_instead_of_close_check_->GetValue()) {
    s.minimize_instead_of_close(minimize_instead_of_close_check_->GetValue());
    changed = true;
  }
  if (s.auto_start() != auto_start_check_->GetValue()) {
    s.auto_start(auto_start_check_->GetValue());
    changed = true;
  }
  if (s.start_sync_at_start() != start_sync_at_start_check_->GetValue()) {
    s.start_sync_at_start(start_sync_at_start_check_->GetValue());
    changed = true;
  }
  if (s.show_errors() != message_box_error_check_->GetValue()) {
    s.show_errors(message_box_error_check_->GetValue());
    changed = true;
  }
  if (s.show_warnings() != message_box_warning_check_->GetValue()) {
    s.show_warnings(message_box_warning_check_->GetValue());
    changed = true;
  }
  if (s.show_infos() != message_box_info_check_->GetValue()) {
    s.show_infos(message_box_info_check_->GetValue());
    changed = true;
  }
  const DeleteMode delete_mode = delete_mode_radio_->GetSelection() == 1
                                     ? DeleteMode::Permanent
                                     : DeleteMode::RecycleBin;
  if (s.delete_mode() != delete_mode) {
    s.delete_mode(delete_mode);
    changed = true;
  }
  if (s.transfer_limit_kb() !=
      static_cast<uint32_t>(transfer_limit_spin_->GetValue())) {
    s.transfer_limit_kb(
        static_cast<uint32_t>(transfer_limit_spin_->GetValue()));
    changed = true;
  }
  if (s.recycle_bin_days() != recycle_bin_days_spin_->GetValue()) {
    s.recycle_bin_days(
        static_cast<uint16_t>(recycle_bin_days_spin_->GetValue()));
    changed = true;
  }
  if (s.parallel_sync() != parallel_sync_check_->GetValue()) {
    s.parallel_sync(parallel_sync_check_->GetValue());
    changed = true;
  }
  if (worker_threads_choice_->GetSelection() !=
      worker_index(s.worker_threads())) { // [SettingsDialog.md#worker_index]
    s.worker_threads(workers_at(worker_threads_choice_->GetSelection()));
    changed = true;
  }
  const std::wstring recycle_bin_path =
      recycle_bin_path_box_->GetValue().ToStdWstring();
  if (!recycle_bin_path.empty() &&
      RecycleBin::instance().bin_path() !=
          std::filesystem::path(recycle_bin_path)) {
    RecycleBin::instance().bin_path(recycle_bin_path);
    changed = true;
  }
  if (language_choice_->GetSelection() !=
      language_index(s.language())) { // [SettingsDialog.md#language_index]
    s.language(language_code(language_choice_->GetSelection()));
    changed = true;
  }
  if (changed)
    Config::instance().set_changed();
  return true;
}

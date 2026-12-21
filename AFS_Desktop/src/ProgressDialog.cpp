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
#include "ProgressDialog.h"
#include "MainWindow.h"
#include <algorithm>
#include <UtilitiesConfig.h>
import afs_core.synchronize;
import afs_core.config;
import afs_core.parallel_sync;
import utilities.translation;

using namespace AFS_Core;

namespace {
constexpr uint32_t FILE_STEPS = 100; // [ProgressDialog.md#file-progress]
constexpr unsigned MAX_LINES = 4;    // [ProgressDialog.md#lines]

uint64_t
file_steps(const ActiveFile &active) // [ProgressDialog.md#file-progress]
{
  return active.size == 0
             ? 0
             : std::min<uint64_t>(FILE_STEPS,
                                  FILE_STEPS * active.copied / active.size);
}

wxStaticText *new_line(wxWindow *parent)
{
  return new wxStaticText(
      parent, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
      wxST_ELLIPSIZE_MIDDLE |
          wxST_NO_AUTORESIZE); // long paths must not widen the dialog
}

void show(wxStaticText *line, const wxString &text)
{
  if (line->GetLabelText() != text) // an unchanged label must not flicker
    line->SetLabelText(text);
}
} // namespace

BEGIN_EVENT_TABLE(ProgressDialog, wxDialog)
EVT_UPDATE_UI(wxID_CANCEL, ProgressDialog::on_update_cancel_button)
EVT_BUTTON(wxID_CANCEL, ProgressDialog::on_cancel)
END_EVENT_TABLE()

ProgressDialog::ProgressDialog(wxWindow *parent, wxWindowID id,
                               const wxString &title, SyncControler &sc,
                               uint32_t n_files, const wxPoint &pos,
                               const wxSize &size, long style,
                               const wxString &name)
    : wxDialog(parent, id, title, pos, size, style, name), sync_controler_(sc),
      range_(n_files * FILE_STEPS)
{
  wxBoxSizer *main_sizer = new wxBoxSizer(wxVERTICAL);
  gauge_ = new wxGauge(this, wxID_ANY, range_, wxDefaultPosition, wxDefaultSize,
                       wxGA_HORIZONTAL, wxDefaultValidator,
                       wxASCII_STR(wxGaugeNameStr));
  gauge_->SetValue(0);
  main_sizer->Add(gauge_, 1, wxEXPAND | wxALL, 10);
  lines_sizer_ = new wxBoxSizer(wxVERTICAL);
  main_sizer->Add(lines_sizer_, 0, wxEXPAND | wxLEFT | wxRIGHT, 10);
  wxSizer *button_sizer = CreateButtonSizer(wxCANCEL);
  main_sizer->Add(button_sizer, 0, wxALIGN_CENTER_HORIZONTAL | wxBOTTOM, 5);
  SetSizer(main_sizer);
  SetMinSize(FromDIP(wxSize(500, 100)));
  build_lines();
  timer_.Bind(wxEVT_TIMER, &ProgressDialog::on_timer_update, this);
  timer_.Start(100);
}

void ProgressDialog::OnCloseWindow(wxCloseEvent &)
{
  closed_ = true;
  wxDialog::Close();
}

ProgressDialog::~ProgressDialog()
{
  timer_.Stop(); // must not fire on_timer_update() on an object mid-destruction
}

void ProgressDialog::on_update_cancel_button(wxUpdateUIEvent &event)
{
  event.Enable(!can_be_closed_);
}

void ProgressDialog::on_cancel(wxCommandEvent &event)
{
  {
    std::lock_guard<std::mutex> lock(
        mutex_); // [ProgressDialog.md#lock-released-before-wait]
    can_be_closed_ = true;
    timer_.Stop();
    gauge_->SetValue(range_);
  }
  sync_controler_.request_stop(); // [ProgressDialog.md#cancel-waits-here]
  wxBusyCursor busy_cursor;
  while (!sync_controler_.sync_finished()) {
    wxSafeYield(this);
    wxMilliSleep(50);
  }
  event.Skip();
}

void ProgressDialog::build_lines() // [ProgressDialog.md#lines]
{
  const unsigned workers =
      parallel_sync::worker_count(Config::instance().settings());
  if (workers == workers_)
    return;
  workers_ = workers;
  lines_sizer_->Clear(true);
  lines_.clear();
  for (unsigned line = 0; line < std::min(workers, MAX_LINES); ++line)
    lines_.push_back(new_line(this));
  more_ = workers > MAX_LINES ? new_line(this) : nullptr;
  for (wxStaticText *line : lines_)
    lines_sizer_->Add(line, 0, wxEXPAND | wxBOTTOM, 10);
  if (more_ != nullptr)
    lines_sizer_->Add(more_, 0, wxEXPAND | wxBOTTOM, 10);
  Fit();
}

void ProgressDialog::on_timer_update(wxTimerEvent &)
{
  std::lock_guard<std::mutex> lock(
      mutex_); // [ProgressDialog.md#no-yield-under-lock]
  const ProgressSnapshot now = sync_controler_.progress();
  show_bar(now);
  show_lines(now);
}

void ProgressDialog::show_bar(
    const ProgressSnapshot &now) // [ProgressDialog.md#file-progress]
{
  uint64_t steps = now.files_done * FILE_STEPS;
  for (const ActiveFile &active : now.active)
    steps += file_steps(active);
  steps_shown_ = std::max(
      steps_shown_,
      static_cast<uint32_t>(std::min<uint64_t>(
          steps, range_))); // [ProgressDialog.md#gauge-never-overflows]
  gauge_->SetValue(static_cast<int>(steps_shown_));
}

wxString ProgressDialog::line_text(const ActiveFile *active,
                                   const wxString &shown) const
{
  if (workers_ == 1) // [ProgressDialog.md#one-line]
    return active == nullptr || active->file.empty() ? shown
                                                     : wxString(active->file);
  if (active == nullptr)
    return wxEmptyString;
  return active->file.empty() ? wxString(active->item)
                              : wxString(active->item + L": " + active->file);
}

void ProgressDialog::show_lines(
    const ProgressSnapshot &now) // [ProgressDialog.md#lines]
{
  for (std::size_t line = 0; line < lines_.size(); ++line) {
    const auto active = std::ranges::find(now.active, line, &ActiveFile::lane);
    show(lines_[line],
         line_text(active == now.active.end() ? nullptr : &*active,
                   lines_[line]->GetLabelText()));
  }
  if (more_ == nullptr)
    return;
  const auto without_line =
      std::ranges::count_if(now.active, [this](const ActiveFile &active) {
        return active.lane >= lines_.size();
      });
  show(more_,
       without_line == 0
           ? wxString()
           : wxString(translation::translate("progress_more_items",
                                             {std::to_wstring(without_line)})));
}

void ProgressDialog::reset(uint32_t n_files) // [ProgressDialog.md#reuse]
{
  std::lock_guard<std::mutex> lock(mutex_);
  range_ = n_files * FILE_STEPS;
  steps_shown_ = 0;
  can_be_closed_ = false;
  closed_ = false;
  gauge_->SetRange(range_);
  gauge_->SetValue(0);
  build_lines();
  for (wxStaticText *line : lines_)
    line->SetLabelText(wxEmptyString);
  if (more_ != nullptr)
    more_->SetLabelText(wxEmptyString);
  if (!timer_.IsRunning())
    timer_.Start(100);
}

void ProgressDialog::can_be_closed(bool yes_no)
{
  if (!wxThread::IsMain()) { // [ProgressDialog.md#gui-thread-only]
    CallAfter(&ProgressDialog::can_be_closed, yes_no);
    return;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  can_be_closed_ = yes_no;
  if (can_be_closed_) {
    if (timer_.IsRunning())
      timer_.Stop();
    gauge_->SetValue(range_);
  }
}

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

#include <wx/dialog.h>
#include <wx/modalhook.h>
#include <deque>
#include <functional>
#include <vector>

namespace guitest {

using DialogAction = std::function<void(wxDialog &)>;

class ModalDialogWatcher
    : public wxModalDialogHook { // [ModalDialogWatcher.md#ModalDialogWatcher]
public:
  static ModalDialogWatcher &instance();
  void expect(const wxString &title, DialogAction action);
  void choose_path(const wxString &title,
                   const wxString &path); // [ModalDialogWatcher.md#choose_path]
  void answer(
      const wxString &title,
      int button_id); // wxID_OK, wxID_YES, wxID_NO ... - the dialog's return code, not the wxYES/wxNO style flags [ModalDialogWatcher.md#answer]
  bool has_pending_expectations() const { return !expected_.empty(); }
  const std::vector<wxString> &unexpected_dialogs() const
  {
    return unexpected_;
  }
  const std::vector<wxString> &answered_messages() const { return answered_; }
  const std::vector<wxString> &dialogs_left_open() const
  {
    return left_open_;
  } // [ModalDialogWatcher.md#left-open]
  void reset();
  int dialogs_entered() const
  {
    return entered_;
  } // [ModalDialogWatcher.md#dialogs_entered]
protected:
  int Enter(wxDialog *dialog) override;

private:
  void end_if_left_open(wxDialog &dialog);
  int entered_ = 0;
  struct Expectation {
    wxString title;
    DialogAction action;
    int answer = wxID_NONE;
    wxString path{};
  };
  std::deque<Expectation> expected_;
  std::vector<wxString> unexpected_;
  std::vector<wxString> answered_;
  std::vector<wxString> left_open_;
};

} // namespace guitest

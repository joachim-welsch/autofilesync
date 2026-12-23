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

#include <cstdint>
#include <mutex>
#include <string>
#include <chrono>
#include <set>
#include <vector>
#include <memory>
#include <optional>
#include <stdint.h>
#include <ctime>
#include <fstream>
#include <map>
#include <filesystem>
#include <utility>
#include <system_error>
#include <string_view>
#include <atomic>
#include <array>
#include <cstddef>
#ifdef _WXWIDGETS
#include <wx/app.h>
#endif
#include <exception>
#include <stack>
#include <thread>
#include <condition_variable>
#include <boost/property_tree/ptree_fwd.hpp>
import afs_core.synchronize;

class ProgressDialog : public wxDialog {
  bool closed_ = false;
  bool can_be_closed_ = false;
  AFS_Core::SyncControler &sync_controler_;
  mutable std::mutex mutex_;

public:
  ProgressDialog(wxWindow *parent, wxWindowID id, const wxString &title,
                 AFS_Core::SyncControler &, uint32_t n_files,
                 const wxPoint &pos = wxDefaultPosition,
                 const wxSize &size = wxDefaultSize,
                 long style = wxDEFAULT_DIALOG_STYLE,
                 const wxString &name = wxASCII_STR(wxDialogNameStr));
  virtual ~ProgressDialog();

  void OnCloseWindow(wxCloseEvent &event);
  bool closed() const { return closed_; }
  bool can_be_closed() const { return can_be_closed_; }
  void can_be_closed(bool);
  void reset(uint32_t n_files); // [ProgressDialog.md#reuse]
private:
  void on_cancel(wxCommandEvent &event);
  void on_timer_update(wxTimerEvent &);
  void on_update_cancel_button(wxUpdateUIEvent &event);
  void build_lines(); // [ProgressDialog.md#lines]
  void show_bar(const AFS_Core::ProgressSnapshot
                    &now); // [ProgressDialog.md#file-progress]
  void show_lines(
      const AFS_Core::ProgressSnapshot &now); // [ProgressDialog.md#lines]
  wxString line_text(const AFS_Core::ActiveFile *active,
                     const wxString &shown) const;

  wxGauge *gauge_ = nullptr;
  wxBoxSizer *lines_sizer_ = nullptr;
  std::vector<wxStaticText *> lines_;
  wxStaticText *more_ = nullptr; // [ProgressDialog.md#lines]
  unsigned workers_ = 0;
  wxTimer timer_;
  uint32_t range_ = 0;
  uint32_t steps_shown_ = 0; // [ProgressDialog.md#bar-never-goes-back]
  DECLARE_EVENT_TABLE()
};

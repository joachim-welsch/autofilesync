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
#include <functional>
#include <string>
#include <cstdint>
#include <chrono>
#include <set>
#include <vector>
#include <memory>
#include <optional>
#include <wx/dnd.h>
export module afs_desktop.view_commands;
export import afs_core.sync_item;

extern "C++" {
class wxWindow;
class wxMenu;
} // not the wx headers: g++ 15 rejects an interface that reaches wxColour

export namespace view_commands {           // [ViewCommands.md#view_commands]
void request(wxWindow &from, int command); // [ViewCommands.md#request]
void request_new_sync(wxWindow &from, const std::wstring &path,
                      bool as_source); // [ViewCommands.md#request_new_sync]
void fill_item_menu(wxMenu &menu, const AFS_Core::SyncItem &item,
                    bool single); // [ViewCommands.md#fill_item_menu]
std::wstring folder_of(const AFS_Core::SyncItem &item,
                       bool source); // [ViewCommands.md#folder_of]
void open_folder(wxWindow &from, const AFS_Core::SyncItem &item,
                 int command); // [ViewCommands.md#folder_of]

class PathDropTarget
    : public wxFileDropTarget { // [ViewCommands.md#PathDropTarget]
public:
  using Dropped = std::function<void(const std::wstring &path)>;
  explicit PathDropTarget(Dropped dropped) : dropped_(std::move(dropped)) {}
  bool OnDropFiles(wxCoord, wxCoord, const wxArrayString &paths) override;

private:
  Dropped dropped_;
};
} // namespace view_commands

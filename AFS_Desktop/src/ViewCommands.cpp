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
#include <wx/dnd.h>
#include <wx/menu.h>
#include <functional>
#include <string>
#include <cstdint>
#include <chrono>
#include <set>
#include <vector>
#include <memory>
#include <optional>
#include <filesystem>
module afs_desktop.view_commands;
import afs_desktop.id;
import afs_desktop.local_presence;
import afs_desktop.utilwx;
import utilities.translation;
using namespace AFS_Core;

using AFS_Core::SyncItem;
using std::wstring;
using Utilities::translation::translate;
using utilwx::tul;

namespace view_commands {

void request(wxWindow &from, int command) // [ViewCommands.md#request]
{
  wxQueueEvent(wxGetTopLevelParent(&from),
               new wxCommandEvent(wxEVT_MENU, command));
}

void request_new_sync(wxWindow &from, const wstring &path,
                      bool as_source) // [ViewCommands.md#request_new_sync]
{
  auto *const event = new wxCommandEvent(wxEVT_MENU, tul(id::NewSyncHere));
  event->SetString(path);
  event->SetInt(as_source);
  wxQueueEvent(wxGetTopLevelParent(&from), event);
}

void fill_item_menu(wxMenu &menu, const SyncItem &item,
                    bool single) // [ViewCommands.md#fill_item_menu]
{
  menu.Append(tul(id::EditSync), translate("context_edit"))->Enable(single);
  menu.AppendCheckItem(tul(id::ToggleSyncEnabled), translate("context_active"))
      ->Check(item.enabled());
  menu.Append(tul(id::OpenSourceFolder), translate("context_open_source"))
      ->Enable(single && !LocalPresence::remote(item.source()));
  menu.Append(tul(id::OpenTargetFolder), translate("context_open_target"))
      ->Enable(single && !LocalPresence::remote(item.target()));
  menu.AppendSeparator();
  menu.Append(tul(id::DeleteSync), translate("context_delete"));
}

wstring folder_of(const SyncItem &item,
                  bool source) // [ViewCommands.md#folder_of]
{
  const std::filesystem::path path = source ? item.source() : item.target();
  return item.sync_item_type() == AFS_Core::SyncItemType::File
             ? path.parent_path().wstring()
             : path.wstring();
}

void open_folder(wxWindow &from, const SyncItem &item, int command)
{
  utilwx::open_folder(&from,
                      folder_of(item, command == tul(id::OpenSourceFolder)));
}

bool PathDropTarget::OnDropFiles(
    wxCoord, wxCoord,
    const wxArrayString &paths) // [ViewCommands.md#PathDropTarget]
{
  if (paths.empty())
    return false;
  dropped_(paths.front().ToStdWstring());
  return true;
}

} // namespace view_commands

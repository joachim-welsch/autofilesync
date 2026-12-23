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
#include <tuple>
#include "GuiTest.h"
#include <wx/config.h>
#include "GuiTestSandbox.h"
#include "ModalDialogWatcher.h"
#ifdef _MACOS
#include "ForegroundApp.h"
#endif
#include "UserActions.h"
#include "ViewActions.h"
#include "SyncActions.h"
#include "ListCtrl.h"
#include <filesystem>
#include <functional>
#include <wx/app.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <UtilitiesConfig.h>
import afs_desktop.id;
import afs_desktop.utilwx;
import afs_core.sync_state;
import afs_core.item_status;
import afs_core.config;
import afs_core.synchronize;
import utilities.recycle_bin;
import utilities.str_util;

using namespace AFS_Core;

namespace fs = std::filesystem;
using utilwx::tul;

namespace guitest {
namespace {

std::string read_file(const fs::path &pathname)
{
  std::ostringstream content;
  content << std::ifstream(pathname).rdbuf();
  return content.str();
}

std::string
fingerprint(const fs::directory_entry &file) // [GuiTest.md#entries_of]
{
  std::error_code ignored;
  const auto written = std::chrono::duration_cast<std::chrono::nanoseconds>(
                           file.last_write_time(ignored).time_since_epoch())
                           .count(); // libc++ counts file time in __int128
  return ":" + std::to_string(file.file_size(ignored)) + ":" +
         std::to_string(std::hash<std::string>()(read_file(file.path()))) +
         ":" + std::to_string(written);
}

std::vector<std::string>
entries_of(const fs::path &directory) // [GuiTest.md#entries_of]
{
  std::vector<std::string> entries;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(directory, ec), end;
       !ec && it != end; it.increment(ec))
    entries.push_back(
        it->path().lexically_relative(directory).generic_string() +
        (it->is_regular_file(ec) ? fingerprint(*it) : ""));
  std::sort(entries.begin(), entries.end());
  return entries;
}

bool belongs_to_the_run(const fs::path &entry) // [GuiTest.md#sandbox-entries]
{
  static const std::vector<std::string> OF_THE_RUN = {
      "AppData", "Local", "Library",      ".config", ".cache", ".local",
      "tmp",     ".ssh",  "GuiTests.ini", "quelle",  "ziel"};
  const std::string name = entry.filename().string();
  return std::ranges::find(OF_THE_RUN, name) != OF_THE_RUN.end() ||
         entry.extension() == ".log";
}

std::vector<std::string> left_in_sandbox() // [GuiTest.md#sandbox-entries]
{
  std::vector<std::string> entries;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(GuiTestSandbox::root(), ec), end;
       !ec && it != end; it.increment(ec)) {
    if (it.depth() == 0 && belongs_to_the_run(it->path()))
      it.disable_recursion_pending();
    else
      entries.push_back(it->path()
                            .lexically_relative(GuiTestSandbox::root())
                            .generic_string());
  }
  std::sort(entries.begin(), entries.end());
  return entries;
}

bool stop_running_sync(MainWindow &window) // [GuiTest.md#sync-stopped]
{
  SyncInterface &sync = window.sync_interface();
  if (sync.act_sync_type() == SyncType::None && !Synchronize::has_instance())
    return false;
  if (sync.is_continuously_syncing())
    sync.stop_continuous_sync();
  else
    sync.stop_sync();
  wait_until_sync_finished(window);
  return true;
}

wxString first_of(
    const std::vector<wxString> &names) // [GuiTest.md#both-branches-wxstring]
{
  return names.empty() ? wxString() : names.front();
}

ApplicationState capture_state()
{
  ApplicationState state;
  for (const auto &item : Config::instance().syncitems())
    state.sync_item_names.push_back(util::wstring_to_string(item.name()));
  for (const auto &account : Config::instance().ssh_accounts_snapshot())
    state.ssh_account_names.push_back(account.name());
  for (const auto &device : Config::instance().devices_snapshot())
    state.device_ids.push_back(device.id);
  state.config_file = read_file(GuiTestSandbox::config_file());
  state.source_entries = entries_of(GuiTestSandbox::source_dir());
  state.target_entries = entries_of(GuiTestSandbox::target_dir());
  state.sandbox_entries = left_in_sandbox();
  state.recycle_bin = RecycleBin::instance().bin_path();
  state.config_pathname = Config::instance().pathname();
  state.language = Config::instance().settings().language();
  return state;
}

} // namespace

void GuiTest::SetUp()
{
  ModalDialogWatcher::instance().reset();
  before_ = capture_state();
}

void GuiTest::TearDown()
{
  wxConfig::Get()->DeleteGroup("/Grid"); // [GuiTest.md#grid-layout-forgotten]
  const bool sync_left_running =
      stop_running_sync(main_window()); // [GuiTest.md#sync-stopped]
  const fs::path recycle_bin_left =
      RecycleBin::instance()
          .bin_path(); // [GuiTest.md#compared-before-restored]
  const std::wstring config_pathname_left = Config::instance().pathname();
  const std::string language_left = Config::instance().settings().language();
  RecycleBin::instance().bin_path(before_.recycle_bin);
  Config::instance().pathname(before_.config_pathname);
  if (read_file(GuiTestSandbox::config_file()) !=
      before_.config_file) // [GuiTest.md#autosave-undone]
    std::ofstream(GuiTestSandbox::config_file()) << before_.config_file;
  std::ignore =
      Config::instance().read(GuiTestSandbox::config_file().wstring());
  main_window().set_title(); // [GuiTest.md#title-follows]
  std::error_code ignored;
  std::filesystem::remove_all(sync_state_dir(),
                              ignored); // [GuiTest.md#sync-state-removed]
  std::filesystem::remove_all(item_status::directory(), ignored);
  show_view(main_window(), id::View_List); // [GuiTest.md#list-view-restored]
  main_window().update();                  // [GuiTest.md#window-updated]
  const ApplicationState after = capture_state();
  EXPECT_EQ(before_.sync_item_names, after.sync_item_names)
      << "Die Konfiguration wurde verändert.";
  EXPECT_EQ(before_.ssh_account_names, after.ssh_account_names)
      << "Die SSH-Verbindungen wurden verändert.";
  EXPECT_EQ(before_.device_ids, after.device_ids)
      << "Die verbundenen Handys wurden verändert.";
  EXPECT_EQ(before_.source_entries, after.source_entries)
      << "Das Quellverzeichnis wurde verändert.";
  EXPECT_EQ(before_.target_entries, after.target_entries)
      << "Das Zielverzeichnis wurde verändert.";
  EXPECT_EQ(before_.sandbox_entries, after.sandbox_entries)
      << "In der Sandbox blieb etwas zurück oder fehlt.";
  EXPECT_FALSE(sync_left_running)
      << "Am Ende des Tests lief noch eine Synchronisation.";
  EXPECT_EQ(before_.recycle_bin, recycle_bin_left)
      << "Der Pfad des Papierkorbs wurde verändert.";
  EXPECT_EQ(before_.config_pathname, config_pathname_left)
      << "Der Dateiname der Konfiguration wurde verändert.";
  EXPECT_EQ(before_.language, language_left)
      << "Die Sprache der Oberfläche wurde verändert.";
  if (before_.source_entries != after.source_entries ||
      before_.target_entries != after.target_entries)
    GuiTestSandbox::
        reset_source_and_target(); // [GuiTestSandbox.md#reset_source_and_target]
  ModalDialogWatcher &watcher = ModalDialogWatcher::instance();
  EXPECT_TRUE(watcher.unexpected_dialogs().empty())
      << "Unerwarteter Dialog: " << first_of(watcher.unexpected_dialogs());
  EXPECT_TRUE(
      watcher.dialogs_left_open().empty()) // [GuiTest.md#left-open-reported]
      << "Der Dialog wurde nicht geschlossen und nach Ablauf der Frist "
         "abgebrochen: "
      << first_of(watcher.dialogs_left_open());
  EXPECT_FALSE(watcher.has_pending_expectations())
      << "Ein erwarteter Dialog wurde nie geöffnet.";
  watcher.reset();
#ifdef _MACOS
  settle_window_server(); // [GuiTest.md#settle-between-tests]
#endif
}

MainWindow &GuiTest::main_window() const
{
  return *static_cast<MainWindow *>(wxTheApp->GetTopWindow());
}

ListCtrl *GuiTest::sync_item_list() const
{
  return dynamic_cast<ListCtrl *>(find(main_window(), tul(id::ListCtrl)));
}

bool GuiTest::list_shows(const std::wstring &sync_item_name) const
{
  ListCtrl *list = sync_item_list();
  if (list == nullptr)
    return false;
  for (long i = 0; i < list->GetItemCount(); ++i) {
    if (list->GetItemText(i).ToStdWstring() == sync_item_name)
      return true;
  }
  return false;
}

} // namespace guitest

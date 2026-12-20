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
#include "GuiTest.h"
#include "EventPump.h"
#include "GuiTestSandbox.h"
#include "ModalDialogWatcher.h"
#include "RestoredSettings.h"
#include "SandboxTree.h"
#include "SettingsDialogDriver.h"
#include "SyncActions.h"
#include "SyncItemDialogDriver.h"
#include "UserActions.h"
#include <UtilitiesConfig.h>
import afs_desktop.id;
import afs_desktop.text_resources;
import afs_desktop.utilwx;
import afs_core.config;
import utilities.translation;

using namespace AFS_Core;

using utilwx::tul;

namespace guitest {
namespace {

wxString no_files() // translated at the call, once the catalogue is bound
{
  return translation::translate("info");
}
wxString warnings_box()
{
  return translation::translate("synchronisation") + L": " +
         translation::translate("warning");
}
wxString infos_box()
{
  return translation::translate("synchronisation") + L": " +
         translation::translate("info");
}

void filter_messages(MainWindow &window, bool errors, bool warnings,
                     bool infos) // [SyncMessagesTest.md#filter_messages]
{
  SettingsInput input;
  input.show_errors = errors;
  input.show_warnings = warnings;
  input.show_infos = infos;
  ModalDialogWatcher::instance().expect(txt::settings(),
                                        fill_settings_dialog(input));
  activate_menu_item(window, tul(id::EditSettings));
  pump();
}

SyncItemInput dir_sync(const wxString &name,
                       const std::filesystem::path &source,
                       const std::filesystem::path &target)
{
  SyncItemInput input{name, source.string(), target.string()};
  input.type = SyncItemType::Dir;
  return input;
}

const std::vector<wxString> &answered()
{
  return ModalDialogWatcher::instance().answered_messages();
}

} // namespace

TEST_F(
    GuiTest,
    UnerreichbareQuelleWarntTrotzMeldungsfilter) // [SyncMessagesTest.md#unreachable-source]
{
  const RestoredSettings restored;
  filter_messages(main_window(), false, false, false);
  const std::filesystem::path missing =
      GuiTestSandbox::root() / "gibt-es-nicht";
  ASSERT_TRUE(
      add_sync_item(main_window(), dir_sync("guitest-warnung", missing,
                                            GuiTestSandbox::target_dir())));
  ModalDialogWatcher::instance().answer(no_files(), wxID_OK);
  ModalDialogWatcher::instance().answer(warnings_box(), wxID_OK);

  ASSERT_TRUE(sync_once(main_window()));

  ASSERT_EQ(answered().size(), 2u) << "Die Warnbox nach dem Lauf fehlt.";
  EXPECT_TRUE(
      answered()[1].StartsWith(translation::translate("warning") + L": "))
      << answered()[1];
  EXPECT_TRUE(answered()[1].Contains(missing.string()))
      << "Die Warnbox nennt die unerreichbare Quelle nicht: " << answered()[1];
  EXPECT_TRUE(ModalDialogWatcher::instance().unexpected_dialogs().empty())
      << "Ein unerwarteter Dialog erschien.";
}

TEST_F(
    GuiTest,
    AbgewaehlteWarnungSchweigtBeiUnerreichbarerQuelle) // [SyncMessagesTest.md#unreachable-source]
{
  const RestoredSettings restored;
  filter_messages(main_window(), true, true, false);
  SyncItemInput input =
      dir_sync("guitest-still", GuiTestSandbox::root() / "gibt-es-nicht",
               GuiTestSandbox::target_dir());
  input.options.warn_if_unreachable = false;
  ASSERT_TRUE(add_sync_item(main_window(), input));
  ModalDialogWatcher::instance().answer(no_files(), wxID_OK);

  ASSERT_TRUE(sync_once(main_window()));

  EXPECT_EQ(answered().size(), 1u)
      << "Trotz abgewählter Warnung erschien eine Meldungsbox.";
  EXPECT_TRUE(ModalDialogWatcher::instance().unexpected_dialogs().empty())
      << "Ein unerwarteter Dialog erschien.";
}

TEST_F(GuiTest, MeldungsfilterAusUnterdruecktDieFehlerbox)
{
  const RestoredSettings restored;
  filter_messages(main_window(), false, false, false);
  SyncItemInput input =
      dir_sync("guitest-still", GuiTestSandbox::root() / "gibt-es-nicht",
               GuiTestSandbox::target_dir());
  input.options.warn_if_unreachable = false;
  ASSERT_TRUE(add_sync_item(main_window(), input));
  ModalDialogWatcher::instance().answer(no_files(), wxID_OK);

  ASSERT_TRUE(sync_once(main_window()));

  EXPECT_EQ(answered().size(), 1u)
      << "Trotz abgewähltem Filter erschien eine Meldungsbox.";
}

TEST_F(GuiTest,
       WarnungDesEinzelsyncsErscheintMitFilter) // [SyncMessagesTest.md#levels]
{
  const RestoredSettings restored;
  filter_messages(main_window(), true, true, false);
  const SandboxTree tree(GuiTestSandbox::root() / "warnung",
                         {{"quelle/leer.txt", ""}, {"ziel/", ""}});
  ASSERT_TRUE(add_sync_item(
      main_window(),
      dir_sync("guitest-warnung", tree.path("quelle"), tree.path("ziel"))));
  ModalDialogWatcher::instance().answer(warnings_box(), wxID_OK);

  ASSERT_TRUE(sync_once(main_window()));

  ASSERT_EQ(answered().size(), 1u)
      << "Die Warnung zur leeren Quelldatei erschien nicht.";
  EXPECT_TRUE(
      answered().front().StartsWith(translation::translate("warning") + L": "))
      << answered().front();
  EXPECT_TRUE(answered().front().Contains("leer.txt")) << answered().front();
}

TEST_F(GuiTest,
       InfoDesEinzelsyncsErscheintMitFilter) // [SyncMessagesTest.md#levels]
{
  const RestoredSettings restored;
  filter_messages(main_window(), true, true, true);
  const SandboxTree tree(GuiTestSandbox::root() / "info",
                         {{"quelle/bericht.txt", "Bericht"}, {"ziel/", ""}});
  ASSERT_TRUE(
      add_sync_item(main_window(), dir_sync("guitest-info", tree.path("quelle"),
                                            tree.path("ziel"))));
  ModalDialogWatcher::instance().answer(infos_box(), wxID_OK);

  ASSERT_TRUE(sync_once(main_window()));

  ASSERT_EQ(answered().size(), 1u) << "Die Infos des Laufs erschienen nicht.";
  EXPECT_TRUE(
      answered().front().Contains(translation::translate("info") + L": "))
      << answered().front();
  EXPECT_TRUE(answered().front().Contains("bericht.txt"))
      << "Die kopierte Datei fehlt in der Info-Box: " << answered().front();
  EXPECT_TRUE(tree.exists("ziel/bericht.txt"));
}

TEST_F(
    GuiTest,
    FortlaufenderBetriebZeigtKeineMeldungsbox) // [SyncMessagesTest.md#continuous-is-silent]
{
  const RestoredSettings restored;
  filter_messages(main_window(), true, true, true);
  const SandboxTree tree(GuiTestSandbox::root() / "fortlaufend-still",
                         {{"quelle/bericht.txt", "Bericht"}, {"ziel/", ""}});
  ASSERT_TRUE(add_sync_item(main_window(),
                            dir_sync("guitest-fortlaufend-still",
                                     tree.path("quelle"), tree.path("ziel"))));

  activate_menu_item(main_window(), tul(id::StartSync));
  ASSERT_TRUE(
      wait_until([&tree] { return tree.exists("ziel/bericht.txt"); }, 10000));
  activate_menu_item(main_window(), tul(id::StopSync));
  ASSERT_TRUE(wait_until_sync_finished(main_window()));

  EXPECT_TRUE(answered().empty());
  EXPECT_TRUE(ModalDialogWatcher::instance().unexpected_dialogs().empty())
      << "Der fortlaufende Betrieb zeigte eine Box: "
      << ModalDialogWatcher::instance().unexpected_dialogs().front();
}

} // namespace guitest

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
#include "SandboxTree.h"
#include "SyncActions.h"
#include "SyncItemDialogDriver.h"
#include "UserActions.h"
#include "RestoredSettings.h"
#include "ProgressDialog.h"
#include <wx/gauge.h>
#include <wx/utils.h>
#include <algorithm>
#include <UtilitiesConfig.h>
import afs_desktop.id;
import afs_desktop.utilwx;
import utilities.translation;
import afs_core.config;

using namespace AFS_Core;

using utilwx::tul;

namespace guitest {
namespace {

constexpr int MANY_FILES = 1500; // [ProgressDialogTest.md#MANY_FILES]

FileContents many_files()
{
  FileContents files{{"ziel/", ""}};
  for (int i = 0; i < MANY_FILES; ++i)
    files.push_back(
        {"quelle/datei" + std::to_string(i) + ".txt", std::string(4096, 'x')});
  return files;
}

SyncItemInput dir_sync(const SandboxTree &tree, const wxString &name)
{
  SyncItemInput input{name, tree.path("quelle").string(),
                      tree.path("ziel").string()};
  input.type = SyncItemType::Dir;
  return input;
}

std::size_t copied_files(const SandboxTree &tree)
{
  std::size_t count = 0;
  for (const std::string &entry : tree.entries())
    count += entry.starts_with("ziel/") ? 1 : 0;
  return count;
}

} // namespace

TEST_F(
    GuiTest,
    FortschrittsdialogZeigtAktuelleDateiUndSchliesstSich) // [ProgressDialogTest.md#FortschrittsdialogZeigtAktuelleDateiUndSchliesstSich]
{
  const SandboxTree tree(GuiTestSandbox::root() / "fortschritt", many_files());
  ASSERT_TRUE(
      add_sync_item(main_window(), dir_sync(tree, "guitest-fortschritt")));

  activate_menu_item(main_window(), tul(id::SyncOnce));
  ASSERT_TRUE(wait_until([] { return progress_dialog() != nullptr; }))
      << "Der Fortschrittsdialog erschien nicht.";
  ProgressDialog &dialog = *progress_dialog();
  EXPECT_EQ(dialog.GetTitle(), translation::translate("progress_title"));
  EXPECT_TRUE(wait_until([&dialog] {
    return current_file_shown(dialog).Contains("datei");
  })) << "Der Dialog zeigt keine Datei an, zuletzt: "
      << current_file_shown(dialog);
  EXPECT_TRUE(find(dialog, wxID_CANCEL)->IsEnabled())
      << "Abbrechen ist während des Laufs gesperrt.";

  ASSERT_TRUE(wait_until_sync_finished(main_window()));
  EXPECT_TRUE(wait_until([] { return progress_dialog() == nullptr; }))
      << "Der Fortschrittsdialog blieb nach dem Lauf offen.";
  EXPECT_EQ(copied_files(tree), MANY_FILES);
}

TEST_F(
    GuiTest,
    FortschrittsbalkenRuecktMitJederDateiVor) // [ProgressDialogTest.md#FortschrittsbalkenRuecktMitJederDateiVor]
{
  const SandboxTree tree(GuiTestSandbox::root() / "balken", many_files());
  ASSERT_TRUE(add_sync_item(main_window(), dir_sync(tree, "guitest-balken")));

  activate_menu_item(main_window(), tul(id::SyncOnce));
  ASSERT_TRUE(wait_until([] { return progress_dialog() != nullptr; }))
      << "Der Fortschrittsdialog erschien nicht.";
  const int range = gauge_of(*progress_dialog())->GetRange();
  const std::optional<ProgressWatch> watch = watch_progress_dialog();
  ASSERT_TRUE(watch) << "Der Fortschrittsdialog blieb nach dem Lauf offen.";
  ASSERT_TRUE(wait_until_sync_finished(main_window()));

  EXPECT_EQ(range % MANY_FILES, 0)
      << "Der Balken ist nicht auf die Dateien des Laufs eingeteilt.";
  EXPECT_GT(std::ranges::count_if(
                watch->bar_values,
                [range](int value) { return value > 0 && value < range; }),
            1)
      << "Der Balken rückte während des Laufs nicht vor.";
  EXPECT_TRUE(std::ranges::is_sorted(watch->bar_values))
      << "Der Balken sprang zurück.";
  EXPECT_EQ(watch->bar_values.back(), range)
      << "Der Balken war am Ende nicht voll.";
  EXPECT_GT(watch->files.size(), 1u)
      << "Der Dialog nannte nicht nacheinander verschiedene Dateien.";
  EXPECT_EQ(copied_files(tree), MANY_FILES);
}

TEST_F(
    GuiTest,
    ZaehlenZeigtWartecursorBisDerDialogErscheint) // [ProgressDialogTest.md#ZaehlenZeigtWartecursorBisDerDialogErscheint]
{
  const SandboxTree tree(GuiTestSandbox::root() / "zaehlen", many_files());
  ASSERT_TRUE(add_sync_item(main_window(), dir_sync(tree, "guitest-zaehlen")));
  ASSERT_FALSE(wxIsBusy());

  activate_menu_item(main_window(), tul(id::SyncOnce));
  ASSERT_EQ(main_window().sync_interface().act_sync_type(),
            SyncType::CountFiles)
      << "Der Lauf begann nicht mit dem Zählen.";
  EXPECT_TRUE(wxIsBusy()) << "Während des Zählens fehlt der Wartecursor.";
  ASSERT_TRUE(wait_until([] { return progress_dialog() != nullptr; }))
      << "Der Fortschrittsdialog erschien nicht.";
  EXPECT_FALSE(wxIsBusy()) << "Der Wartecursor blieb, obwohl der "
                              "Fortschrittsdialog schon offen ist.";

  ASSERT_TRUE(wait_until_sync_finished(main_window()));
  EXPECT_FALSE(wxIsBusy()) << "Der Wartecursor blieb nach dem Lauf.";
  EXPECT_EQ(copied_files(tree), MANY_FILES);
}

TEST_F(
    GuiTest,
    AbbrechenImFortschrittsdialogBeendetDenLauf) // [ProgressDialogTest.md#AbbrechenImFortschrittsdialogBeendetDenLauf]
{
  const SandboxTree tree(GuiTestSandbox::root() / "abbruch", many_files());
  ASSERT_TRUE(add_sync_item(main_window(), dir_sync(tree, "guitest-abbruch")));

  activate_menu_item(main_window(), tul(id::SyncOnce));
  ASSERT_TRUE(wait_until([] { return progress_dialog() != nullptr; }))
      << "Der Fortschrittsdialog erschien nicht.";
  ASSERT_TRUE(click_on(find(*progress_dialog(), wxID_CANCEL)))
      << "Abbrechen ließ sich nicht klicken.";
  ASSERT_TRUE(wait_until_sync_finished(main_window()))
      << "Nach Abbrechen kam der Lauf nicht zur Ruhe.";

  const std::size_t copied = copied_files(tree);
  EXPECT_LT(copied, MANY_FILES) << "Abbrechen hat den Lauf nicht unterbrochen.";
  EXPECT_TRUE(wait_until([] { return progress_dialog() == nullptr; }))
      << "Der Fortschrittsdialog blieb nach Abbrechen offen.";
  EXPECT_TRUE(sync_menu_item_enabled(main_window(), tul(id::SyncOnce)))
      << "Nach Abbrechen bleibt \"Einmal synchronisieren\" gesperrt.";
  EXPECT_TRUE(sync_menu_item_enabled(main_window(), tul(id::StartSync)));
}

TEST_F(
    GuiTest,
    FortschrittsdialogNenntBeiGleichzeitigenLaeufenJedesItem) // [ProgressDialogTest.md#parallel]
{
  const RestoredSettings restored;
  Config::instance().settings().parallel_sync(true);
  Config::instance().settings().worker_threads(2);
  const SandboxTree fotos(GuiTestSandbox::root() / "fotos", many_files());
  const SandboxTree musik(GuiTestSandbox::root() / "musik", many_files());
  ASSERT_TRUE(add_sync_item(main_window(), dir_sync(fotos, "guitest-fotos")));
  ASSERT_TRUE(add_sync_item(main_window(), dir_sync(musik, "guitest-musik")));

  activate_menu_item(main_window(), tul(id::SyncOnce));
  ASSERT_TRUE(wait_until([] { return progress_dialog() != nullptr; }))
      << "Der Fortschrittsdialog erschien nicht.";
  ProgressDialog &dialog = *progress_dialog();
  EXPECT_EQ(lines_shown(dialog).size(), 2u)
      << "Der Dialog hat nicht je Lauf eine Zeile.";
  const auto names_both = [&dialog] {
    const std::vector<wxString> lines = lines_shown(dialog);
    const auto shows = [&lines](const wxString &item) {
      return std::ranges::any_of(lines, [&item](const wxString &line) {
        return line.StartsWith(item) && line.Contains("datei");
      });
    };
    return shows("guitest-fotos") && shows("guitest-musik");
  };
  EXPECT_TRUE(wait_until(names_both))
      << "Der Dialog nannte nicht beide Items zugleich, zuletzt: "
      << lines_shown(dialog).front() << " | " << lines_shown(dialog).back();
  const std::optional<ProgressWatch> watch = watch_progress_dialog();
  ASSERT_TRUE(watch) << "Der Fortschrittsdialog blieb nach dem Lauf offen.";

  ASSERT_TRUE(wait_until_sync_finished(main_window()));
  EXPECT_TRUE(std::ranges::is_sorted(watch->bar_values))
      << "Der Balken sprang zurück.";
  EXPECT_EQ(watch->bar_values.back(), gauge_of(dialog)->GetRange())
      << "Der Balken war am Ende nicht voll.";
  EXPECT_EQ(copied_files(fotos), MANY_FILES);
  EXPECT_EQ(copied_files(musik), MANY_FILES);
}

TEST_F(
    GuiTest,
    FortschrittsdialogHatOhneGleichzeitigeLaeufeEineZeile) // [ProgressDialogTest.md#one-line]
{
  const SandboxTree tree(GuiTestSandbox::root() / "einzeln", many_files());
  ASSERT_TRUE(add_sync_item(main_window(), dir_sync(tree, "guitest-einzeln")));

  activate_menu_item(main_window(), tul(id::SyncOnce));
  ASSERT_TRUE(wait_until([] { return progress_dialog() != nullptr; }))
      << "Der Fortschrittsdialog erschien nicht.";
  ProgressDialog &dialog = *progress_dialog();
  EXPECT_EQ(lines_shown(dialog).size(), 1u);
  EXPECT_TRUE(wait_until(
      [&dialog] { return current_file_shown(dialog).Contains("datei"); }));
  EXPECT_FALSE(current_file_shown(dialog).StartsWith("guitest-einzeln"))
      << "Mit einem Lauf nennt die Zeile nur die Datei.";

  ASSERT_TRUE(wait_until_sync_finished(main_window()));
}

} // namespace guitest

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
#include "SyncActions.h"
#include "SyncItemDialogDriver.h"
#include "UserActions.h"
#include "Canvas.h"
#include <wx/treectrl.h>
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

const wxString sync_item_name = "guitest-baumansicht-gegenseite";
const wxString FIRST_NAME = "guitest-baum-erste";
const wxString SECOND_NAME = "guitest-baum-zweite";

struct Trees { // [TreeViewCrossSelectionTest.md#Trees]
  wxTreeCtrl *source = nullptr;
  wxTreeCtrl *target = nullptr;
  explicit Trees(wxFrame &window)
  {
    activate_menu_item(window, tul(id::View_Tree));
    pump();
    if (wxWindow *canvas = wxWindow::FindWindowByName("source", &window))
      source = dynamic_cast<wxTreeCtrl *>(find(*canvas, ID_SRC_TREE_CTRL));
    if (wxWindow *canvas = wxWindow::FindWindowByName("target", &window))
      target = dynamic_cast<wxTreeCtrl *>(find(*canvas, ID_SRC_TREE_CTRL));
  }
  bool found() const { return source != nullptr && target != nullptr; }
  wxTreeItemId source_item(const std::filesystem::path &path) const
  {
    return find_tree_item_for_path(*source, path);
  }
  wxTreeItemId target_item(const std::filesystem::path &path) const
  {
    return find_tree_item_for_path(*target, path);
  }
};

std::filesystem::path sandbox_dir(const char *name)
{
  return GuiTestSandbox::root() / name;
}

SyncItemInput sync_between(const wxString &name,
                           const std::filesystem::path &source,
                           const std::filesystem::path &target)
{
  return SyncItemInput{name, source.string(), target.string()};
}

bool exists(const wxString &name)
{
  return Config::instance().find_by_name(name.ToStdWstring()).has_value();
}

} // namespace

TEST_F(
    GuiTest,
    LinksclickImBaumZeigtDenPfadAufDerAnderenSeite) // [TreeViewCrossSelectionTest.md#LinksclickImBaumZeigtDenPfadAufDerAnderenSeite]
{
  const SyncItemInput input{sync_item_name,
                            GuiTestSandbox::source_dir().string(),
                            GuiTestSandbox::target_dir().string()};
  ModalDialogWatcher::instance().expect(txt::add_synchronisation(),
                                        fill_sync_item_dialog(input));
  activate_menu_item(main_window(), tul(id::File_new_Synchronization));
  pump();
  ASSERT_TRUE(Config::instance()
                  .find_by_name(sync_item_name.ToStdWstring())
                  .has_value())
      << "Die Synchronisation wurde nicht angelegt.";

  activate_menu_item(main_window(), tul(id::View_Tree));
  pump();

  wxWindow *source_canvas =
      wxWindow::FindWindowByName("source", &main_window());
  wxWindow *target_canvas =
      wxWindow::FindWindowByName("target", &main_window());
  ASSERT_NE(source_canvas, nullptr)
      << "Das Quell-Panel der Baumansicht wurde nicht gefunden.";
  ASSERT_NE(target_canvas, nullptr)
      << "Das Ziel-Panel der Baumansicht wurde nicht gefunden.";
  wxTreeCtrl *source_tree =
      dynamic_cast<wxTreeCtrl *>(find(*source_canvas, ID_SRC_TREE_CTRL));
  wxTreeCtrl *target_tree =
      dynamic_cast<wxTreeCtrl *>(find(*target_canvas, ID_SRC_TREE_CTRL));
  ASSERT_NE(source_tree, nullptr)
      << "Der Baum des Quell-Panels wurde nicht gefunden.";
  ASSERT_NE(target_tree, nullptr)
      << "Der Baum des Ziel-Panels wurde nicht gefunden.";

  const wxTreeItemId source_item =
      find_tree_item_for_path(*source_tree, GuiTestSandbox::source_dir());
  const wxTreeItemId target_item =
      find_tree_item_for_path(*target_tree, GuiTestSandbox::target_dir());
  ASSERT_TRUE(source_item.IsOk())
      << "Der Quellordner der Synchronisation fehlt im Baum.";
  ASSERT_TRUE(target_item.IsOk())
      << "Der Zielordner der Synchronisation fehlt im Baum.";
  source_tree->EnsureVisible(source_item);
  pump();

  ASSERT_TRUE(click_on(*source_tree, source_item))
      << "Der Quellordner konnte nicht angeklickt werden.";
  EXPECT_EQ(target_tree->GetSelection(), target_item)
      << "Der Klick auf den Quellordner haette den zugehoerigen Zielordner "
         "auswaehlen sollen.";

  source_tree->SelectItem(this_computer_node(
      *source_tree)); // and the other way round: clicking the target side reveals the source
  target_tree->EnsureVisible(target_item);
  pump();
  ASSERT_TRUE(click_on(*target_tree, target_item))
      << "Der Zielordner konnte nicht angeklickt werden.";
  EXPECT_EQ(source_tree->GetSelection(), source_item)
      << "Der Klick auf den Zielordner haette den zugehoerigen Quellordner "
         "auswaehlen sollen.";
}

TEST_F(
    GuiTest,
    AuswahlPerTastaturNimmtDieAndereSeiteMit) // [TreeViewCrossSelectionTest.md#AuswahlPerTastaturNimmtDieAndereSeiteMit]
{
  ASSERT_TRUE(add_sync_item(main_window(),
                            sync_between(FIRST_NAME, sandbox_dir("quelle-eins"),
                                         sandbox_dir("ziel-eins"))));
  ASSERT_TRUE(add_sync_item(
      main_window(), sync_between(SECOND_NAME, sandbox_dir("quelle-zwei"),
                                  sandbox_dir("ziel-zwei"))));
  const Trees trees(main_window());
  ASSERT_TRUE(trees.found());

  trees.target->SelectItem(trees.target_item(sandbox_dir("ziel-eins")));
  pump();
  ASSERT_EQ(trees.source->GetSelection(),
            trees.source_item(sandbox_dir("quelle-eins")));

  trees.target->SelectItem(trees.target_item(sandbox_dir("ziel-zwei")));
  pump();
  EXPECT_EQ(trees.source->GetSelection(),
            trees.source_item(sandbox_dir("quelle-zwei")))
      << "Die Quellseite blieb auf der vorher ausgewählten Synchronisation "
         "stehen.";

  ModalDialogWatcher::instance().answer(
      translation::translate("confirm_delete_title"), wxID_YES);
  activate_menu_item(main_window(), tul(id::DeleteSync));
  pump();
  EXPECT_FALSE(exists(SECOND_NAME))
      << "Gelöscht werden sollte die zuletzt ausgewählte Synchronisation.";
  EXPECT_TRUE(exists(FIRST_NAME))
      << "Die vorher ausgewählte Synchronisation wurde gelöscht.";
}

TEST_F(
    GuiTest,
    ZwischenordnerHebtDieAuswahlDerAnderenSeiteAuf) // [TreeViewCrossSelectionTest.md#ZwischenordnerHebtDieAuswahlDerAnderenSeiteAuf]
{
  ASSERT_TRUE(add_sync_item(main_window(),
                            sync_between(FIRST_NAME, sandbox_dir("quelle-eins"),
                                         sandbox_dir("ziel-eins"))));
  ASSERT_TRUE(add_sync_item(
      main_window(), sync_between(SECOND_NAME, sandbox_dir("quelle-zwei"),
                                  sandbox_dir("ziel-zwei"))));
  const Trees trees(main_window());
  ASSERT_TRUE(trees.found());
  trees.source->SelectItem(trees.source_item(sandbox_dir("quelle-eins")));
  pump();
  ASSERT_EQ(trees.target->GetSelection(),
            trees.target_item(sandbox_dir("ziel-eins")));

  ASSERT_TRUE(trees.source_item(GuiTestSandbox::root()).IsOk())
      << "Der gemeinsame Ordner zweier Quellen hat keinen eigenen Knoten.";
  trees.source->SelectItem(trees.source_item(GuiTestSandbox::root()));
  pump();
  EXPECT_NE(trees.target->GetSelection(),
            trees.target_item(sandbox_dir("ziel-eins")))
      << "Ein Ordner ohne Synchronisation darf das Ziel der vorigen nicht "
         "ausgewählt lassen.";
  EXPECT_EQ(trees.source->GetSelection(),
            trees.source_item(GuiTestSandbox::root()))
      << "Die eigene Auswahl ging beim Abwählen der Zielseite verloren.";
}

TEST_F(
    GuiTest,
    GleicheQuelleMitZweiZielenTrifftDasGewaehlteZiel) // [TreeViewCrossSelectionTest.md#GleicheQuelleMitZweiZielenTrifftDasGewaehlteZiel]
{
  ASSERT_TRUE(add_sync_item(main_window(),
                            sync_between(FIRST_NAME, sandbox_dir("quelle"),
                                         sandbox_dir("ziel-eins"))));
  ASSERT_TRUE(add_sync_item(main_window(),
                            sync_between(SECOND_NAME, sandbox_dir("quelle"),
                                         sandbox_dir("ziel-zwei"))));
  const Trees trees(main_window());
  ASSERT_TRUE(trees.found());
  const wxTreeItemId second_target =
      trees.target_item(sandbox_dir("ziel-zwei"));

  trees.target->SelectItem(second_target);
  pump();
  ASSERT_EQ(trees.source->GetSelection(),
            trees.source_item(sandbox_dir("quelle")));
  trees.source->SelectItem(this_computer_node(*trees.source));
  trees.target->SelectItem(second_target);
  trees.source->SelectItem(trees.source_item(sandbox_dir("quelle")));
  pump();
  EXPECT_EQ(trees.target->GetSelection(), second_target)
      << "Die Auswahl der gemeinsamen Quelle sprang auf das erste Ziel zurück.";

  ModalDialogWatcher::instance().answer(
      translation::translate("confirm_delete_title"), wxID_YES);
  activate_menu_item(main_window(), tul(id::DeleteSync));
  pump();
  EXPECT_FALSE(exists(SECOND_NAME))
      << "Gelöscht werden sollte die Synchronisation des ausgewählten Ziels.";
  EXPECT_TRUE(exists(FIRST_NAME))
      << "Gelöscht wurde die erste Synchronisation mit derselben Quelle.";
}

TEST_F(
    GuiTest,
    AuswahlUndZugeklappteOrdnerUeberstehenEineAenderung) // [TreeViewCrossSelectionTest.md#AuswahlUndZugeklappteOrdnerUeberstehenEineAenderung]
{
  ASSERT_TRUE(add_sync_item(main_window(),
                            sync_between(FIRST_NAME, sandbox_dir("quelle-eins"),
                                         sandbox_dir("ziel-eins"))));
  Trees trees(main_window());
  ASSERT_TRUE(trees.found());
  trees.source->SelectItem(trees.source_item(sandbox_dir("quelle-eins")));
  pump();

  Config::instance().add(
      SyncItem(L"guitest-baum-dritte", SyncItemType::Tree,
               (sandbox_dir("abseits") / "quelle-drei").wstring(),
               sandbox_dir("ziel-drei").wstring(), L"*"));
  ASSERT_TRUE(add_sync_item(main_window(),
                            sync_between(SECOND_NAME,
                                         sandbox_dir("abseits") / "quelle-zwei",
                                         sandbox_dir("ziel-zwei"))));
  pump();
  ASSERT_TRUE(trees.source_item(sandbox_dir("abseits")).IsOk())
      << "Der gemeinsame Ordner zweier Quellen hat keinen eigenen Knoten.";
  EXPECT_EQ(trees.source->GetSelection(),
            trees.source_item(sandbox_dir("quelle-eins")))
      << "Die Auswahl der Quellseite ging beim Neuaufbau verloren.";
  EXPECT_EQ(trees.target->GetSelection(),
            trees.target_item(sandbox_dir("ziel-eins")))
      << "Die Auswahl der Zielseite ging beim Neuaufbau verloren.";
  EXPECT_TRUE(
      trees.source->IsExpanded(trees.source_item(sandbox_dir("abseits"))))
      << "Ein neuer Ordner ist zugeklappt und versteckt seine Synchronisation.";

  trees.source->Collapse(trees.source_item(sandbox_dir("abseits")));
  ModalDialogWatcher::instance().answer(
      translation::translate("confirm_delete_title"), wxID_YES);
  activate_menu_item(main_window(), tul(id::DeleteSync));
  pump();
  ASSERT_FALSE(exists(FIRST_NAME));
  EXPECT_FALSE(
      trees.source->IsExpanded(trees.source_item(sandbox_dir("abseits"))))
      << "Der zugeklappte Ordner klappte beim Neuaufbau wieder auf.";
}

} // namespace guitest

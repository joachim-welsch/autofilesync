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
#include "ModalDialogWatcher.h"
#include "SyncActions.h"
#include "SyncItemDialogDriver.h"
#include "UserActions.h"
#include "Canvas.h"
#include "SyncItemDialog.h"
#include <wx/choice.h>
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

const wxString sync_item_name = "guitest-baumansicht";

struct SourceTree { // [TreeViewContextMenuTest.md#SourceTree]
  wxTreeCtrl *tree = nullptr;
  wxTreeItemId item;
  explicit SourceTree(wxFrame &window)
  {
    activate_menu_item(window, tul(id::View_Tree));
    pump();
    if (wxWindow *canvas = wxWindow::FindWindowByName("source", &window))
      tree = dynamic_cast<wxTreeCtrl *>(find(*canvas, ID_SRC_TREE_CTRL));
    if (tree != nullptr)
      item = find_tree_item_for_path(*tree, GuiTestSandbox::source_dir());
  }
};

struct ContextMenu { // [TreeViewContextMenuTest.md#ContextMenu]
  wxMenu menu;
  explicit ContextMenu(wxTreeCtrl &tree)
  {
    dynamic_cast<Canvas &>(*tree.GetParent()).fill_context_menu(menu);
  }
  bool offers(id command) const
  {
    return menu.FindItem(tul(command)) != nullptr;
  }
};

void choose(wxTreeCtrl &tree, id command) // [TreeViewContextMenuTest.md#choose]
{
  wxCommandEvent chosen(wxEVT_MENU, tul(command));
  tree.GetParent()->GetEventHandler()->ProcessEvent(chosen);
  pump();
}

struct ShownDialog { // [TreeViewContextMenuTest.md#ShownDialog]
  wxString source = "<kein Dialog>";
  wxString target = "<kein Dialog>";
  wxString type = "<kein Dialog>";
};

ShownDialog dialog_after_drop(
    wxTreeCtrl &tree,
    const std::filesystem::path &dropped) // [TreeViewContextMenuTest.md#drop]
{
  ShownDialog shown;
  ModalDialogWatcher::instance().expect(
      txt::add_synchronisation(), [&shown](wxDialog &dialog) {
        shown = {value_of(find(dialog, ID_SOURCE_DIR_BOX)),
                 value_of(find(dialog, ID_TARGET_DIR_BOX)),
                 dynamic_cast<wxChoice &>(*find(dialog, ID_TYPE_CHOICE))
                     .GetStringSelection()};
        dialog.EndModal(wxID_CANCEL);
      });
  dynamic_cast<Canvas &>(*tree.GetParent()).on_dropped(dropped.wstring());
  pump();
  return shown;
}

bool enabled_in_config()
{
  const auto item =
      Config::instance().find_by_name(sync_item_name.ToStdWstring());
  return item && item->enabled();
}

void add_neighbour() // [TreeViewContextMenuTest.md#add_neighbour]
{
  const std::filesystem::path root = GuiTestSandbox::root();
  Config::instance().add(SyncItem(L"guitest-nachbar", SyncItemType::Tree,
                                  (root / "nachbar-quelle").wstring(),
                                  (root / "nachbar-ziel").wstring(), L"*"));
}

SyncItemInput sandbox_sync()
{
  return SyncItemInput{sync_item_name, GuiTestSandbox::source_dir().string(),
                       GuiTestSandbox::target_dir().string()};
}

SyncItemInput with_new_source(SyncItemInput input)
{
  input.source = (GuiTestSandbox::root() / "neue-quelle").string();
  return input;
}

std::wstring source_in_config()
{
  const auto item =
      Config::instance().find_by_name(sync_item_name.ToStdWstring());
  return item ? item->source() : L"<fehlt>";
}

bool edit_and_delete_enabled_for(
    wxWindow &
        invoking_canvas) // [TreeViewContextMenuTest.md#edit_and_delete_enabled_for]
{
  wxMenu menu;
  menu.Append(tul(id::EditSync), "&Editiere");
  menu.Append(tul(id::DeleteSync), L"&Lösche");
  menu.SetInvokingWindow(&invoking_canvas);
  menu.UpdateUI();
  menu.SetInvokingWindow(nullptr);
  return menu.IsEnabled(tul(id::EditSync)) &&
         menu.IsEnabled(tul(id::DeleteSync));
}

} // namespace

TEST_F(GuiTest, KontextmenueInBaumansichtAktivWennSyncItemAusgewaehlt)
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
  ASSERT_NE(source_canvas, nullptr)
      << "Das Quell-Panel der Baumansicht wurde nicht gefunden.";
  wxTreeCtrl *tree =
      dynamic_cast<wxTreeCtrl *>(find(*source_canvas, ID_SRC_TREE_CTRL));
  ASSERT_NE(tree, nullptr) << "Der Baum des Quell-Panels wurde nicht gefunden.";

  tree->SelectItem(this_computer_node(
      *tree)); // nothing belonging to the SyncItem selected yet: still grayed out
  pump();
  EXPECT_FALSE(edit_and_delete_enabled_for(*source_canvas))
      << "Das Kontextmenue sollte ohne Auswahl eines SyncItem deaktiviert "
         "sein.";

  const wxTreeItemId source_item =
      find_tree_item_for_path(*tree, GuiTestSandbox::source_dir());
  ASSERT_TRUE(source_item.IsOk())
      << "Der Quellordner der Synchronisation fehlt im Baum.";
  tree->SelectItem(source_item);
  pump();
  EXPECT_TRUE(edit_and_delete_enabled_for(*source_canvas))
      << "Das Kontextmenue sollte bedienbar sein, wenn der Quellordner des "
         "SyncItem ausgewaehlt ist.";
}

TEST_F(
    GuiTest,
    DoppelklickImBaumOeffnetDieSynchronisation) // [TreeViewContextMenuTest.md#keys-and-double-click]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync()));
  const SourceTree source(main_window());
  ASSERT_TRUE(source.item.IsOk())
      << "Der Quellordner der Synchronisation fehlt im Baum.";

  const SyncItemInput edited = with_new_source(sandbox_sync());
  ModalDialogWatcher::instance().expect(txt::edit_synchronisation(),
                                        fill_sync_item_dialog(edited));
  ASSERT_TRUE(click_on(*source.tree, source.item, true))
      << "Der Quellordner ließ sich nicht doppelt anklicken.";
  pump();

  EXPECT_EQ(source_in_config(), edited.source.ToStdWstring())
      << "Der Doppelklick öffnete keinen Dialog oder die Änderung kam nicht "
         "an.";
}

TEST_F(
    GuiTest,
    EnterImBaumOeffnetDieSynchronisation) // [TreeViewContextMenuTest.md#keys-and-double-click]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync()));
  const SourceTree source(main_window());
  ASSERT_TRUE(source.item.IsOk())
      << "Der Quellordner der Synchronisation fehlt im Baum.";
  ASSERT_TRUE(select_by_click(*source.tree, source.item))
      << "Der Quellordner nahm Auswahl und Fokus nicht an.";

  const SyncItemInput edited = with_new_source(sandbox_sync());
  ModalDialogWatcher::instance().expect(txt::edit_synchronisation(),
                                        fill_sync_item_dialog(edited));
  ASSERT_TRUE(press_return());
  wait_until([&edited] {
    return source_in_config() == edited.source.ToStdWstring();
  }); // [UserActions.md#select_by_click]
  pump();

  EXPECT_EQ(source_in_config(), edited.source.ToStdWstring())
      << "Enter öffnete keinen Dialog oder die Änderung kam nicht an.";
}

TEST_F(
    GuiTest,
    EntfImBaumLoeschtNachRueckfrage) // [TreeViewContextMenuTest.md#keys-and-double-click]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync()));
  const SourceTree source(main_window());
  ASSERT_TRUE(source.item.IsOk())
      << "Der Quellordner der Synchronisation fehlt im Baum.";
  ASSERT_TRUE(
      select_by_click(*source.tree, source.tree->GetItemParent(source.item)))
      << "Der übergeordnete Ordner nahm Auswahl und Fokus nicht an.";
  ASSERT_TRUE(press_delete());
  pump();
  ASSERT_TRUE(Config::instance()
                  .find_by_name(sync_item_name.ToStdWstring())
                  .has_value())
      << "Entf auf einem bloßen Ordner hat gelöscht.";
  EXPECT_TRUE(ModalDialogWatcher::instance().answered_messages().empty())
      << "Entf auf einem bloßen Ordner hat etwas gefragt.";

  ASSERT_TRUE(select_by_click(*source.tree, source.item))
      << "Der Quellordner nahm Auswahl und Fokus nicht an.";
  ModalDialogWatcher::instance().answer(
      translation::translate("confirm_delete_title"), wxID_YES);
  ASSERT_TRUE(press_delete());
  wait_until([] {
    return !ModalDialogWatcher::instance().answered_messages().empty();
  }); // [UserActions.md#select_by_click]
  pump();

  ASSERT_EQ(ModalDialogWatcher::instance().answered_messages().size(), 1u)
      << "Es wurde ohne Rückfrage gelöscht.";
  EXPECT_FALSE(Config::instance()
                   .find_by_name(sync_item_name.ToStdWstring())
                   .has_value())
      << "Die Synchronisation steht noch in der Konfiguration.";
}

TEST_F(
    GuiTest,
    KontextmenueImBaumRichtetSichNachDemKnoten) // [TreeViewContextMenuTest.md#menu-by-node]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync()));
  add_neighbour();
  const SourceTree source(main_window());
  ASSERT_TRUE(source.item.IsOk())
      << "Der Quellordner der Synchronisation fehlt im Baum.";

  source.tree->SelectItem(source.item);
  pump();
  const ContextMenu on_item(*source.tree);
  EXPECT_TRUE(on_item.offers(id::EditSync) && on_item.offers(id::DeleteSync))
      << "Bearbeiten oder Löschen fehlt auf der Synchronisation.";
  ASSERT_TRUE(on_item.offers(id::ToggleSyncEnabled) &&
              on_item.offers(id::OpenFolder));
  EXPECT_TRUE(on_item.menu.IsChecked(tul(id::ToggleSyncEnabled)))
      << "Eine aktive Synchronisation ist nicht als aktiv angehakt.";
  EXPECT_TRUE(on_item.menu.IsEnabled(tul(id::OpenFolder)))
      << "Ein Ordner dieses Computers lässt sich nicht öffnen.";
  EXPECT_FALSE(on_item.offers(id::NewSyncHere));

  const wxTreeItemId folder =
      find_tree_item_for_path(*source.tree, GuiTestSandbox::root());
  ASSERT_TRUE(folder.IsOk()) << "Der gemeinsame Ordner zweier "
                                "Synchronisationen hat keinen eigenen Knoten.";
  source.tree->SelectItem(folder);
  pump();
  const ContextMenu on_folder(*source.tree);
  EXPECT_TRUE(on_folder.offers(id::NewSyncHere) &&
              on_folder.offers(id::OpenFolder))
      << "Ein bloßer Ordner bietet keine neue Synchronisation an.";
  EXPECT_FALSE(on_folder.offers(id::EditSync) ||
               on_folder.offers(id::DeleteSync))
      << "Ein bloßer Ordner bietet Bearbeiten oder Löschen an.";

  source.tree->SelectItem(this_computer_node(*source.tree));
  pump();
  const ContextMenu on_place(*source.tree);
  EXPECT_TRUE(on_place.offers(id::File_new_Synchronization));
  EXPECT_EQ(on_place.menu.GetMenuItemCount(), 1u)
      << "Der Ort bietet mehr an als eine neue Synchronisation.";
}

TEST_F(
    GuiTest,
    AktivImKontextmenueSchaltetDieSynchronisationAbUndAn) // [TreeViewContextMenuTest.md#toggle]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync()));
  const SourceTree source(main_window());
  ASSERT_TRUE(source.item.IsOk())
      << "Der Quellordner der Synchronisation fehlt im Baum.";
  source.tree->SelectItem(source.item);
  pump();

  choose(*source.tree, id::ToggleSyncEnabled);
  EXPECT_FALSE(enabled_in_config()) << "Die Synchronisation ist noch aktiv.";
  ASSERT_EQ(source.tree->GetSelection(),
            find_tree_item_for_path(*source.tree, GuiTestSandbox::source_dir()))
      << "Die Auswahl ging beim Abschalten verloren.";
  EXPECT_FALSE(
      ContextMenu(*source.tree).menu.IsChecked(tul(id::ToggleSyncEnabled)))
      << "Eine abgeschaltete Synchronisation ist noch angehakt.";

  choose(*source.tree, id::ToggleSyncEnabled);
  EXPECT_TRUE(enabled_in_config())
      << "Die Synchronisation ließ sich nicht wieder einschalten.";
}

TEST_F(
    GuiTest,
    NeueSynchronisationFuerOrdnerBelegtDieAngeklickteSeiteVor) // [TreeViewContextMenuTest.md#new-here]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync()));
  add_neighbour();
  const SourceTree source(main_window());
  ASSERT_TRUE(source.item.IsOk())
      << "Der Quellordner der Synchronisation fehlt im Baum.";
  wxTreeCtrl *target = dynamic_cast<wxTreeCtrl *>(find(
      *wxWindow::FindWindowByName("target", &main_window()), ID_SRC_TREE_CTRL));
  ASSERT_NE(target, nullptr);
  const wxTreeItemId folder =
      find_tree_item_for_path(*target, GuiTestSandbox::root());
  ASSERT_TRUE(folder.IsOk())
      << "Der gemeinsame Ordner zweier Ziele hat keinen eigenen Knoten.";
  target->SelectItem(folder);
  pump();

  wxString shown_source = "<kein Dialog>", shown_target = "<kein Dialog>";
  ModalDialogWatcher::instance().expect(
      txt::add_synchronisation(), [&](wxDialog &dialog) {
        shown_source = value_of(find(dialog, ID_SOURCE_DIR_BOX));
        shown_target = value_of(find(dialog, ID_TARGET_DIR_BOX));
        dialog.EndModal(wxID_CANCEL);
      });
  choose(*target, id::NewSyncHere);

  EXPECT_EQ(shown_target, wxString(GuiTestSandbox::root().wstring()))
      << "Der angeklickte Ordner steht nicht als Ziel im Dialog.";
  EXPECT_TRUE(shown_source.empty())
      << "Die Quelle ist vorbelegt: " << shown_source;
}

TEST_F(
    GuiTest,
    OrdnerOeffnenMeldetEinenFehlendenOrdner) // [TreeViewContextMenuTest.md#open-folder]
{
  SyncItemInput missing = sandbox_sync();
  missing.source = (GuiTestSandbox::root() / "gibt-es-nicht").string();
  missing.type = SyncItemType::
      Dir; // a file synchronisation would open the folder above, which exists
  ASSERT_TRUE(add_sync_item(main_window(), missing));
  activate_menu_item(main_window(), tul(id::View_Tree));
  pump();
  wxTreeCtrl *tree = dynamic_cast<wxTreeCtrl *>(find(
      *wxWindow::FindWindowByName("source", &main_window()), ID_SRC_TREE_CTRL));
  ASSERT_NE(tree, nullptr);
  tree->SelectItem(
      find_tree_item_for_path(*tree, GuiTestSandbox::root() / "gibt-es-nicht"));
  pump();
  std::filesystem::remove_all(GuiTestSandbox::root() / "gibt-es-nicht");
  ASSERT_FALSE(
      std::filesystem::exists(GuiTestSandbox::root() / "gibt-es-nicht"));

  ModalDialogWatcher::instance().answer(translation::translate("error"),
                                        wxID_OK);
  choose(*tree, id::OpenFolder);

  ASSERT_EQ(ModalDialogWatcher::instance().answered_messages().size(), 1u)
      << "Der fehlende Ordner wurde nicht gemeldet.";
  EXPECT_TRUE(
      ModalDialogWatcher::instance().answered_messages().front().Contains(
          "gibt-es-nicht"))
      << "Die Meldung nennt den Ordner nicht.";
}

TEST_F(
    GuiTest,
    AbgelegterOrdnerBelegtDieSeiteDesBaumsVor) // [TreeViewContextMenuTest.md#drop]
{
  const SandboxTree dropped(GuiTestSandbox::root() / "abgelegt",
                            {{"ordner/brief.txt", "Brief"}});
  activate_menu_item(main_window(), tul(id::View_Tree));
  pump();
  wxTreeCtrl *source = dynamic_cast<wxTreeCtrl *>(find(
      *wxWindow::FindWindowByName("source", &main_window()), ID_SRC_TREE_CTRL));
  wxTreeCtrl *target = dynamic_cast<wxTreeCtrl *>(find(
      *wxWindow::FindWindowByName("target", &main_window()), ID_SRC_TREE_CTRL));
  ASSERT_NE(source, nullptr);
  ASSERT_NE(target, nullptr);
  const wxString folder = dropped.path("ordner").wstring(),
                 file = dropped.path("ordner/brief.txt").wstring();

  const ShownDialog folder_on_source =
      dialog_after_drop(*source, dropped.path("ordner"));
  EXPECT_EQ(folder_on_source.source, folder)
      << "Der abgelegte Ordner steht nicht als Quelle im Dialog.";
  EXPECT_TRUE(folder_on_source.target.empty())
      << "Das Ziel ist vorbelegt: " << folder_on_source.target;
  EXPECT_EQ(folder_on_source.type,
            wxString(sync_item_type_to_str(SyncItemType::Tree)));

  const ShownDialog file_on_source =
      dialog_after_drop(*source, dropped.path("ordner/brief.txt"));
  EXPECT_EQ(file_on_source.source, file)
      << "Die abgelegte Datei steht nicht als Quelle im Dialog.";
  EXPECT_EQ(file_on_source.type,
            wxString(sync_item_type_to_str(SyncItemType::File)))
      << "Eine einzelne Datei ergibt keine Datei-Synchronisation.";

  const ShownDialog file_on_target =
      dialog_after_drop(*target, dropped.path("ordner/brief.txt"));
  EXPECT_EQ(file_on_target.target, folder)
      << "Eine auf das Ziel gelegte Datei steht nicht für ihren Ordner.";
  EXPECT_TRUE(file_on_target.source.empty())
      << "Die Quelle ist vorbelegt: " << file_on_target.source;
  EXPECT_TRUE(Config::instance().syncitems().empty())
      << "Ein abgebrochener Dialog hat eine Synchronisation angelegt.";
}

} // namespace guitest

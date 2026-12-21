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
#include "SandboxTree.h"
#include "SyncActions.h"
#include "SyncItemDialogDriver.h"
#include "UserActions.h"
#include "ViewActions.h"
#include "GridCtrl.h"
#include "ListCtrl.h"
#include "TreeCtrl.h"
#include "SyncItemDialog.h"
#include <wx/config.h>
#include <wx/treectrl.h>
#include <UtilitiesConfig.h>
import afs_desktop.text_resources;
import afs_desktop.id;
import afs_desktop.utilwx;
import afs_core.config;
import afs_core.device;
import utilities.str_util;
import utilities.translation;

using namespace AFS_Core;

using utilwx::tul;

namespace guitest {
namespace {

const wxString FIRST = "guitest-erste";
const wxString SECOND = "guitest-zweite";
constexpr int MISSING_CHECK_MILLISECONDS = 3500; // [ViewsTest.md#tree-missing]

SyncItemInput sandbox_sync(const wxString &name,
                           SyncItemType type = SyncItemType::File)
{
  SyncItemInput input{name, GuiTestSandbox::source_dir().string(),
                      GuiTestSandbox::target_dir().string()};
  input.type = type;
  return input;
}

bool edit_and_delete_enabled_for(
    wxWindow &invoking_window) // [ViewsTest.md#edit_and_delete_enabled_for]
{
  wxMenu menu;
  menu.Append(tul(id::EditSync), "&Editiere");
  menu.Append(tul(id::DeleteSync), L"&Lösche");
  menu.SetInvokingWindow(&invoking_window);
  menu.UpdateUI();
  menu.SetInvokingWindow(nullptr);
  return menu.IsEnabled(tul(id::EditSync)) &&
         menu.IsEnabled(tul(id::DeleteSync));
}

void press(GridCtrl &grid, int key) // [ViewsTest.md#grid-keys]
{
  wxKeyEvent event(wxEVT_KEY_DOWN);
  event.m_keyCode = key;
  event.SetEventObject(&grid);
  grid.GetEventHandler()->ProcessEvent(event);
  pump();
}

std::vector<int> commands_in(const GridCtrl &grid, bool on_row)
{
  wxMenu menu;
  grid.fill_context_menu(menu, on_row);
  std::vector<int> commands;
  for (const wxMenuItem *item : menu.GetMenuItems())
    if (!item->IsSeparator())
      commands.push_back(item->GetId());
  return commands;
}

void choose(GridCtrl &grid, id command)
{
  wxCommandEvent chosen(wxEVT_MENU, tul(command));
  grid.GetEventHandler()->ProcessEvent(chosen);
  pump();
}

std::vector<wxString> names_in(const GridCtrl &grid)
{
  std::vector<wxString> names;
  for (int row = 0; row < grid.GetNumberRows(); ++row)
    names.push_back(grid.name_of(row));
  return names;
}

} // namespace

TEST_F(
    GuiTest,
    AnsichtWechselZeigtGleicheSynchronisationen) // [ViewsTest.md#AnsichtWechselZeigtGleicheSynchronisationen]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  ASSERT_TRUE(
      add_sync_item(main_window(), sandbox_sync(SECOND, SyncItemType::Dir)));

  show_view(main_window(), id::View_Tree);
  ASSERT_NE(source_tree(main_window()), nullptr)
      << "Die Baumansicht erschien nicht.";
  EXPECT_EQ(sync_item_list(), nullptr)
      << "Die Liste blieb neben dem Baum bestehen.";
  EXPECT_TRUE(find_tree_item_for_path(*source_tree(main_window()),
                                      GuiTestSandbox::source_dir())
                  .IsOk())
      << "Die Quelle fehlt im Baum.";
  EXPECT_TRUE(find_tree_item_for_path(*target_tree(main_window()),
                                      GuiTestSandbox::target_dir())
                  .IsOk())
      << "Das Ziel fehlt im Baum.";

  show_view(main_window(), id::View_Grid);
  ASSERT_NE(grid_view(main_window()), nullptr)
      << "Die Tabellenansicht erschien nicht.";
  EXPECT_EQ(source_tree(main_window()), nullptr)
      << "Der Baum blieb neben der Tabelle bestehen.";
  EXPECT_EQ(names_in(*grid_view(main_window())),
            (std::vector<wxString>{FIRST, SECOND}));
  EXPECT_EQ(grid_view(main_window())->GetCellValue(0, grid_column::SOURCE),
            GuiTestSandbox::source_dir().string());

  show_view(main_window(), id::View_List);
  ASSERT_NE(sync_item_list(), nullptr) << "Die Listenansicht erschien nicht.";
  EXPECT_EQ(grid_view(main_window()), nullptr)
      << "Die Tabelle blieb neben der Liste bestehen.";
  EXPECT_TRUE(list_shows(FIRST.ToStdWstring()));
  EXPECT_TRUE(list_shows(SECOND.ToStdWstring()));
}

TEST_F(
    GuiTest,
    ListeUndTabelleZeigenDenStatusJederSynchronisation) // [ViewsTest.md#status-column]
{
  const SandboxTree tree(GuiTestSandbox::root() / "status",
                         {{"quelle/bericht.txt", "Bericht"}, {"ziel/", ""}});
  SyncItemInput input{FIRST, tree.path("quelle").string(),
                      tree.path("ziel").string()};
  input.type = SyncItemType::Dir;
  ASSERT_TRUE(add_sync_item(main_window(), input));
  const wxString never = translation::translate("item_status_never");
  const wxString synchronised = translation::translate(
      "item_status_ok", {translation::translate("age_now")});
  ASSERT_NE(sync_item_list(), nullptr);
  EXPECT_EQ(sync_item_list()->GetItemText(0, ListCtrl::STATUS_COLUMN),
            L"\u25CB " + never)
      << "Der Status steht nicht mit seinem Zeichen in der Liste.";

  ASSERT_TRUE(sync_once(main_window()))
      << "Die Synchronisation ist nicht zu Ende gelaufen.";

  EXPECT_TRUE(wait_until([&] {
    return sync_item_list()->GetItemText(0, ListCtrl::STATUS_COLUMN) ==
           L"\u2713 " + synchronised;
  })) << "Die Liste zeigt nach dem Lauf: "
      << sync_item_list()->GetItemText(0, ListCtrl::STATUS_COLUMN);
  show_view(main_window(), id::View_Grid);
  ASSERT_NE(grid_view(main_window()), nullptr);
  EXPECT_EQ(grid_view(main_window())->GetCellValue(0, grid_column::STATUS),
            synchronised);
  EXPECT_TRUE(grid_view(main_window())->IsReadOnly(0, grid_column::STATUS))
      << "Der Status lässt sich in der Tabelle überschreiben.";
}

TEST_F(GuiTest,
       BaumZeigtNameUndStatusJederSynchronisation) // [ViewsTest.md#tree-status]
{
  const SandboxTree tree(GuiTestSandbox::root() / "status",
                         {{"quelle/bericht.txt", "Bericht"}, {"ziel/", ""}});
  SyncItemInput input{FIRST, tree.path("quelle").string(),
                      tree.path("ziel").string()};
  input.type = SyncItemType::Dir;
  ASSERT_TRUE(add_sync_item(main_window(), input));
  show_view(main_window(), id::View_Tree);
  wxTreeCtrl *source = source_tree(main_window());
  wxTreeCtrl *target = target_tree(main_window());
  ASSERT_NE(source, nullptr);
  ASSERT_NE(target, nullptr);
  const auto source_label = [&] {
    return source->GetItemText(
        find_tree_item_for_path(*source, tree.path("quelle")));
  };
  const wxString target_label =
      target->GetItemText(find_tree_item_for_path(*target, tree.path("ziel")));
  const wxString never = translation::translate("item_status_never");
  const wxString synchronised = translation::translate(
      "item_status_ok", {translation::translate("age_now")});

  EXPECT_TRUE(
      source_label().StartsWith(wxString(tree.path("quelle").wstring())))
      << "Der Ordner steht nicht mehr vorn: " << source_label();
  EXPECT_TRUE(source_label().Contains(FIRST))
      << "Die Quellseite nennt die Synchronisation nicht: " << source_label();
  EXPECT_TRUE(source_label().EndsWith(never))
      << "Die Quellseite zeigt den Status nicht: " << source_label();
  EXPECT_TRUE(target_label.EndsWith(FIRST))
      << "Die Zielseite nennt die Synchronisation nicht: " << target_label;
  EXPECT_TRUE(
      source->IsBold(find_tree_item_for_path(*source, tree.path("quelle"))))
      << "Der Knoten der Synchronisation ist nicht hervorgehoben.";
  EXPECT_FALSE(source->IsBold(this_computer_node(*source)))
      << "Der Ort ist hervorgehoben wie eine Synchronisation.";

  wxTreeEvent hover(wxEVT_TREE_ITEM_GETTOOLTIP, target,
                    find_tree_item_for_path(*target, tree.path("ziel")));
  target->GetEventHandler()->ProcessEvent(hover);
  EXPECT_TRUE(hover.GetToolTip().EndsWith(never))
      << "Der Hinweis der Zielseite zeigt den Status nicht: "
      << hover.GetToolTip();

  ASSERT_TRUE(sync_once(main_window()))
      << "Die Synchronisation ist nicht zu Ende gelaufen.";
  EXPECT_TRUE(wait_until([&] { return source_label().EndsWith(synchronised); }))
      << "Der Baum zeigt nach dem Lauf: " << source_label();
}

TEST_F(GuiTest, BaumGruppiertNachOrt) // [ViewsTest.md#tree-locations]
{
  const std::string phone_id(32, 'a');
  Config::instance().add(
      Device{phone_id, "Mein Handy", std::string(64, 'b'), "ssh-ed25519 AAAA"});
  SshAccount server;
  server.set_name("lager");
  Config::instance().add(server);
  Config::instance().add(SyncItem(FIRST.ToStdWstring(), SyncItemType::Tree,
                                  GuiTestSandbox::source_dir().wstring(),
                                  L"lager:/sicherung/fotos", L"*"));
  Config::instance().add(SyncItem(SECOND.ToStdWstring(), SyncItemType::Tree,
                                  GuiTestSandbox::source_dir().wstring(),
                                  util::string_to_wstring(phone_id) + L":/",
                                  L"*"));
  show_view(main_window(), id::View_Tree);
  wxTreeCtrl *target = target_tree(main_window());
  ASSERT_NE(target, nullptr);

  std::vector<wxTreeItemId> places;
  wxTreeItemIdValue cookie;
  for (wxTreeItemId place =
           target->GetFirstChild(target->GetRootItem(), cookie);
       place.IsOk();
       place = target->GetNextChild(target->GetRootItem(), cookie))
    places.push_back(place);
  ASSERT_EQ(places.size(), 3u)
      << "Erwartet sind dieser Computer, der Server und das Handy.";
  EXPECT_TRUE(target->GetItemText(places[0]).EndsWith(
      translation::translate("tree_root")))
      << "Dieser Computer steht nicht an erster Stelle: "
      << target->GetItemText(places[0]);
  EXPECT_TRUE(target->GetItemText(places[1]).EndsWith("lager"))
      << "Der Server heißt: " << target->GetItemText(places[1]);
  EXPECT_TRUE(target->GetItemText(places[2]).Contains("Mein Handy"))
      << "Das Handy heißt: " << target->GetItemText(places[2]);
  EXPECT_FALSE(target->GetItemText(places[2]).Contains(phone_id))
      << "Das Handy zeigt seine Kennung.";
  EXPECT_TRUE(target->GetItemText(places[2]).EndsWith(SECOND))
      << "Die Synchronisation mit dem ganzen Handy steht nicht an dessen "
         "Knoten.";

  const wxTreeItemId folder = target->GetFirstChild(places[1], cookie);
  ASSERT_TRUE(folder.IsOk()) << "Unter dem Server hängt kein Ordner.";
  EXPECT_TRUE(target->GetItemText(folder).StartsWith("/sicherung/fotos"))
      << "Der Ordner auf dem Server heißt: " << target->GetItemText(folder);
  EXPECT_TRUE(target->GetItemText(folder).EndsWith(FIRST))
      << "Die Synchronisation steht nicht an ihrem Ordner auf dem Server.";

  wxTreeCtrl *source = source_tree(main_window());
  ASSERT_NE(source, nullptr);
  source->SelectItem(
      find_tree_item_for_path(*source, GuiTestSandbox::source_dir()));
  target->SelectItem(places[2]);
  pump();
  EXPECT_EQ(source->GetSelection(),
            find_tree_item_for_path(*source, GuiTestSandbox::source_dir()))
      << "Die Auswahl des Handys hat die gemeinsame Quelle abgewählt.";
}

TEST_F(GuiTest, BaumFasstOrdnerkettenZusammen) // [ViewsTest.md#tree-chains]
{
  const std::filesystem::path root = GuiTestSandbox::root();
  const SandboxTree photos(root / "fotos", {{"urlaub/", ""}, {"familie/", ""}}); // missing sources would carry the missing mark in front of the path
  Config::instance().add(SyncItem(FIRST.ToStdWstring(), SyncItemType::Tree,
                                  (root / "fotos" / "urlaub").wstring(),
                                  (root / "ziel-eins").wstring(), L"*"));
  show_view(main_window(), id::View_Tree);
  wxTreeCtrl *source = source_tree(main_window());
  ASSERT_NE(source, nullptr);
  wxTreeItemIdValue cookie;
  const wxTreeItemId only =
      source->GetFirstChild(this_computer_node(*source), cookie);
  ASSERT_TRUE(only.IsOk());
  EXPECT_TRUE(source->GetItemText(only).StartsWith(
      wxString((root / "fotos" / "urlaub").wstring())))
      << "Der ganze Pfad steht nicht in einem Knoten: "
      << source->GetItemText(only);
  EXPECT_FALSE(source->ItemHasChildren(only));

  Config::instance().add(SyncItem(SECOND.ToStdWstring(), SyncItemType::Tree,
                                  (root / "fotos" / "familie").wstring(),
                                  (root / "ziel-zwei").wstring(), L"*"));
  show_view(main_window(), id::View_List);
  show_view(main_window(), id::View_Tree);
  source = source_tree(main_window());
  ASSERT_NE(source, nullptr);
  const wxTreeItemId shared =
      source->GetFirstChild(this_computer_node(*source), cookie);
  ASSERT_TRUE(shared.IsOk());
  EXPECT_EQ(source->GetItemText(shared), wxString((root / "fotos").wstring()))
      << "Der gemeinsame Ordner zweier Quellen steht nicht als ein Knoten da.";
  EXPECT_EQ(source->GetChildrenCount(shared, false), 2u);
  EXPECT_TRUE(source
                  ->GetItemText(find_tree_item_for_path(
                      *source, root / "fotos" / "urlaub"))
                  .StartsWith("urlaub"))
      << "Unter dem gemeinsamen Ordner steht mehr als der eigene Name.";
  EXPECT_FALSE(source->IsBold(shared))
      << "Der gemeinsame Ordner ist hervorgehoben wie eine Synchronisation.";
}

TEST_F(GuiTest, BaumKennzeichnetFehlendeQuelle) // [ViewsTest.md#tree-missing]
{
  const SandboxTree tree(GuiTestSandbox::root() / "fehlt",
                         {{"quelle/bericht.txt", "Bericht"}, {"ziel/", ""}});
  SyncItemInput input{FIRST, tree.path("quelle").string(),
                      tree.path("ziel").string()};
  input.type = SyncItemType::Dir;
  ASSERT_TRUE(add_sync_item(main_window(), input));
  show_view(main_window(), id::View_Tree);
  wxTreeCtrl *source = source_tree(main_window());
  wxTreeCtrl *target = target_tree(main_window());
  ASSERT_NE(source, nullptr);
  ASSERT_NE(target, nullptr);
  const auto source_label = [&] {
    return source->GetItemText(
        find_tree_item_for_path(*source, tree.path("quelle")));
  };
  const auto target_label = [&] {
    return target->GetItemText(
        find_tree_item_for_path(*target, tree.path("ziel")));
  };
  const wxString not_found = translation::translate("tree_missing");
  pump(MISSING_CHECK_MILLISECONDS);
  EXPECT_FALSE(source_label().Contains(not_found))
      << "Eine vorhandene Quelle ist als fehlend gekennzeichnet: "
      << source_label();

  std::filesystem::remove_all(tree.path("quelle"));
  std::filesystem::remove_all(tree.path("ziel"));
  EXPECT_TRUE(wait_until([&] { return source_label().Contains(not_found); },
                         2 * MISSING_CHECK_MILLISECONDS))
      << "Die gelöschte Quelle ist nicht gekennzeichnet: " << source_label();
  EXPECT_TRUE(source_label().Contains(FIRST))
      << "Die Kennzeichnung hat den Namen verdrängt: " << source_label();
  wxTreeEvent hover(wxEVT_TREE_ITEM_GETTOOLTIP, source,
                    find_tree_item_for_path(*source, tree.path("quelle")));
  source->GetEventHandler()->ProcessEvent(hover);
  EXPECT_TRUE(hover.GetToolTip().Contains(not_found))
      << "Der Hinweis nennt den fehlenden Ordner nicht: " << hover.GetToolTip();
  EXPECT_FALSE(target_label().Contains(not_found))
      << "Ein Ziel, das nur noch angelegt werden muss, gilt als fehlend: "
      << target_label();

  std::filesystem::create_directories(tree.path("quelle"));
  EXPECT_TRUE(wait_until([&] { return !source_label().Contains(not_found); },
                         2 * MISSING_CHECK_MILLISECONDS))
      << "Die Kennzeichnung blieb, obwohl die Quelle wieder da ist: "
      << source_label();
}

TEST_F(
    GuiTest,
    KontextmenueInListeAktivWennZeileAusgewaehlt) // [ViewsTest.md#context-menus]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  ListCtrl *list = sync_item_list();
  ASSERT_NE(list, nullptr);
  wxWindow *list_window = list->GetParent();
  list->SetItemState(0, 0, wxLIST_STATE_SELECTED);
  pump();
  EXPECT_FALSE(edit_and_delete_enabled_for(*list_window))
      << "Das Kontextmenü ist ohne ausgewählte Zeile bedienbar.";

  ASSERT_TRUE(click_on(*list, 0));

  EXPECT_TRUE(edit_and_delete_enabled_for(*list_window))
      << "Das Kontextmenü bleibt mit ausgewählter Zeile gesperrt.";
}

TEST_F(
    GuiTest,
    KontextmenueInTabelleAktivWennZeileAusgewaehlt) // [ViewsTest.md#context-menus]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  wxWindow *grid_window = grid->GetParent();

  grid->SetGridCursor(0, grid_column::SOURCE);
  pump();
  EXPECT_TRUE(edit_and_delete_enabled_for(*grid_window))
      << "Das Kontextmenü bleibt mit Cursor auf einer Zeile gesperrt.";
}

TEST_F(
    GuiTest,
    AktivPerKlickInTabelleAendertKonfiguration) // [ViewsTest.md#grid-editing]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  ASSERT_EQ(grid->GetCellValue(0, grid_column::ACTIVE), "1")
      << "Eine neue Synchronisation ist in der Tabelle nicht aktiv.";

  ASSERT_TRUE(change_grid_cell(*grid, 0, grid_column::ACTIVE, ""));

  const auto item = Config::instance().find_by_name(FIRST.ToStdWstring());
  ASSERT_TRUE(item.has_value());
  EXPECT_FALSE(item->enabled())
      << "Das Abwählen von Aktiv kam nicht in der Konfiguration an.";
}

TEST_F(
    GuiTest,
    LeereQuelleInTabelleWirdAbgelehntUndZurueckgesetzt) // [ViewsTest.md#grid-editing]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  ModalDialogWatcher::instance().answer(translation::translate("error"),
                                        wxID_OK);

  ASSERT_TRUE(change_grid_cell(*grid, 0, grid_column::SOURCE, ""));

  ASSERT_EQ(ModalDialogWatcher::instance().answered_messages().size(), 1u)
      << "Die leere Quelle wurde ohne Meldung angenommen.";
  EXPECT_EQ(ModalDialogWatcher::instance().answered_messages().front(),
            translation::translate("source_target_required"));
  EXPECT_EQ(grid->GetCellValue(0, grid_column::SOURCE),
            GuiTestSandbox::source_dir().string())
      << "Die Tabelle zeigt die leere Quelle weiter an.";
  const auto item = Config::instance().find_by_name(FIRST.ToStdWstring());
  ASSERT_TRUE(item.has_value());
  EXPECT_EQ(item->source(), GuiTestSandbox::source_dir().wstring())
      << "Die leere Quelle kam in die Konfiguration.";
}

TEST_F(GuiTest,
       EinfacherKlickAufNameInTabelleWaehltNurAus) // [ViewsTest.md#grid-clicks]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  ASSERT_TRUE(
      add_sync_item(main_window(), sandbox_sync(SECOND, SyncItemType::Dir)));
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  const int dialogs_before = ModalDialogWatcher::instance().dialogs_entered();

  ASSERT_TRUE(click_on(*grid, 1, grid_column::NAME));
  pump();

  EXPECT_EQ(ModalDialogWatcher::instance().dialogs_entered(), dialogs_before)
      << "Ein einfacher Klick auf den Namen öffnete einen Dialog.";
  EXPECT_EQ(grid->get_selected(), SECOND.ToStdWstring())
      << "Der Klick wählte die Zeile nicht aus.";
  EXPECT_TRUE(grid->IsInSelection(1, grid_column::TARGET))
      << "Der Klick markierte nicht die ganze Zeile.";
}

TEST_F(
    GuiTest,
    RechtsklickInTabelleWaehltDieZeileUnterDemZeiger) // [ViewsTest.md#grid-clicks]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  ASSERT_TRUE(
      add_sync_item(main_window(), sandbox_sync(SECOND, SyncItemType::Dir)));
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  grid->SetGridCursor(0, grid_column::SOURCE);

  wxGridEvent right_click(grid->GetId(), wxEVT_GRID_CELL_RIGHT_CLICK, grid, 1,
                          grid_column::STATUS);
  grid->GetEventHandler()->ProcessEvent(right_click);
  pump();

  EXPECT_EQ(grid->get_selected(), SECOND.ToStdWstring())
      << "Das Kontextmenü gälte der Zeile mit dem Cursor statt der "
         "angeklickten.";
  EXPECT_TRUE(edit_and_delete_enabled_for(*grid->GetParent()));
}

TEST_F(
    GuiTest,
    GeraetePfadInTabelleIstNichtInDerZelleAenderbar) // [ViewsTest.md#grid-device-path]
{
  const std::string phone_id(32, 'a');
  const std::wstring on_phone = util::string_to_wstring(phone_id) + L":/DCIM";
  Config::instance().add(
      Device{phone_id, "Mein Handy", std::string(64, 'b'), "ssh-ed25519 AAAA"});
  Config::instance().add(
      SyncItem(FIRST.ToStdWstring(), SyncItemType::Tree, on_phone,
               GuiTestSandbox::target_dir().wstring(), L"*"));
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  ASSERT_EQ(grid->GetNumberRows(), 1);

  EXPECT_TRUE(grid->GetCellValue(0, grid_column::SOURCE).Contains("Mein Handy"))
      << "Die Tabelle zeigt die Kennung statt des Namens: "
      << grid->GetCellValue(0, grid_column::SOURCE);
  EXPECT_TRUE(grid->IsReadOnly(0, grid_column::SOURCE))
      << "Der angezeigte Name des Handys ließe sich als Pfad speichern.";
  EXPECT_FALSE(grid->IsReadOnly(0, grid_column::TARGET))
      << "Ein gewöhnlicher Ordner ist in der Zelle nicht mehr änderbar.";
  EXPECT_TRUE(grid->IsReadOnly(0, grid_column::NAME));
  const auto item = Config::instance().find_by_name(FIRST.ToStdWstring());
  ASSERT_TRUE(item.has_value());
  EXPECT_EQ(item->source(), on_phone);
}

TEST_F(GuiTest,
       KlickAufUeberschriftSortiertDieTabelle) // [ViewsTest.md#grid-sorting]
{
  const std::vector<wxString> configured{SECOND, FIRST};
  for (const wxString &name : configured)
    Config::instance().add(SyncItem(name.ToStdWstring(), SyncItemType::Tree,
                                    GuiTestSandbox::source_dir().wstring(),
                                    GuiTestSandbox::target_dir().wstring(),
                                    L"*"));
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  ASSERT_EQ(names_in(*grid), configured);
  grid->select(SECOND.ToStdWstring());

  ASSERT_TRUE(click_on_column_label(*grid, grid_column::NAME));
  pump();
  EXPECT_EQ(names_in(*grid), (std::vector<wxString>{FIRST, SECOND}))
      << "Der Klick auf die Überschrift sortierte nicht aufsteigend.";
  EXPECT_TRUE(grid->GetColLabelValue(grid_column::NAME).EndsWith(L"\u25B2"))
      << "Die Überschrift zeigt die Sortierung nicht: "
      << grid->GetColLabelValue(grid_column::NAME);
  EXPECT_EQ(grid->get_selected(), SECOND.ToStdWstring())
      << "Das Sortieren verlor die Auswahl.";

  ASSERT_TRUE(click_on_column_label(*grid, grid_column::NAME));
  pump();
  EXPECT_EQ(names_in(*grid), (std::vector<wxString>{SECOND, FIRST}))
      << "Der zweite Klick sortierte nicht absteigend.";
  EXPECT_TRUE(grid->GetColLabelValue(grid_column::NAME).EndsWith(L"\u25BC"));

  grid->sort_by(grid_column::NAME);
  EXPECT_EQ(names_in(*grid), configured)
      << "Der dritte Klick stellte die Reihenfolge der Konfiguration nicht "
         "wieder her.";
  EXPECT_EQ(grid->GetColLabelValue(grid_column::NAME),
            translation::translate("name"));

  grid->sort_by(grid_column::NAME);
  std::vector<wxString> in_config;
  for (const SyncItem &item : Config::instance().syncitems())
    in_config.push_back(item.name());
  EXPECT_EQ(in_config, configured) << "Das Sortieren der Anzeige hat die "
                                      "Reihenfolge der Abarbeitung geändert.";
}

TEST_F(
    GuiTest,
    TabelleSortiertStatusNachDringlichkeitUndZeigtTypUndArt) // [ViewsTest.md#grid-sorting]
{
  SyncItem switched_off(FIRST.ToStdWstring(), SyncItemType::Tree,
                        GuiTestSandbox::source_dir().wstring(),
                        GuiTestSandbox::target_dir().wstring(), L"*");
  switched_off.enabled(false);
  SyncItem two_way(SECOND.ToStdWstring(), SyncItemType::Dir,
                   GuiTestSandbox::source_dir().wstring(),
                   GuiTestSandbox::target_dir().wstring(), L"*");
  two_way.two_way_sync(true);
  Config::instance().add(switched_off);
  Config::instance().add(two_way);
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  ASSERT_EQ(names_in(*grid), (std::vector<wxString>{FIRST, SECOND}));
  EXPECT_EQ(grid->GetCellValue(0, grid_column::TYPE),
            sync_item_type_to_str(SyncItemType::Tree));
  EXPECT_EQ(grid->GetCellValue(1, grid_column::TYPE),
            sync_item_type_to_str(SyncItemType::Dir));
  EXPECT_EQ(grid->GetCellValue(0, grid_column::MODE),
            translation::translate("mode_backup_short"));
  EXPECT_EQ(grid->GetCellValue(1, grid_column::MODE),
            translation::translate("mode_two_way_short"));
  EXPECT_TRUE(grid->IsReadOnly(0, grid_column::TYPE) &&
              grid->IsReadOnly(0, grid_column::MODE));

  grid->sort_by(grid_column::STATUS);
  EXPECT_EQ(names_in(*grid), (std::vector<wxString>{SECOND, FIRST}))
      << "Die ausgeschaltete Synchronisation steht vor der, die noch laufen "
         "muss.";

  grid->sort_by(grid_column::ACTIVE);
  EXPECT_EQ(names_in(*grid), (std::vector<wxString>{SECOND, FIRST}))
      << "Aktive Synchronisationen stehen nicht zuerst.";
  EXPECT_EQ(grid->GetColLabelValue(grid_column::STATUS),
            translation::translate("column_status"))
      << "Die alte Sortierspalte behielt ihre Markierung.";
}

TEST_F(GuiTest,
       EnterUndEntfInTabelleWirkenAufDieZeile) // [ViewsTest.md#grid-keys]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  grid->SetGridCursor(0, grid_column::SOURCE);
  wxString opened = "<kein Dialog>";
  ModalDialogWatcher::instance().expect(txt::edit_synchronisation(),
                                        [&opened](wxDialog &dialog) {
                                          opened = dialog.GetTitle();
                                          dialog.EndModal(wxID_CANCEL);
                                        });

  press(*grid, WXK_RETURN);

  EXPECT_EQ(opened, txt::edit_synchronisation())
      << "Die Eingabetaste öffnete die Synchronisation nicht.";
  grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  ModalDialogWatcher::instance().answer(
      translation::translate("confirm_delete_title"), wxID_YES);

  press(*grid, WXK_DELETE);

  ASSERT_EQ(ModalDialogWatcher::instance().answered_messages().size(), 1u)
      << "Es wurde ohne Rückfrage gelöscht oder gar nicht gefragt.";
  EXPECT_FALSE(
      Config::instance().find_by_name(FIRST.ToStdWstring()).has_value())
      << "Die Synchronisation steht noch in der Konfiguration.";
}

TEST_F(GuiTest,
       KontextmenueInTabelleRichtetSichNachDerZeile) // [ViewsTest.md#grid-menu]
{
  SyncItemInput missing = sandbox_sync(FIRST, SyncItemType::Dir);
  missing.source = (GuiTestSandbox::root() / "gibt-es-nicht").string();
  ASSERT_TRUE(add_sync_item(main_window(), missing));
  std::filesystem::remove_all(GuiTestSandbox::root() / "gibt-es-nicht");
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  grid->SetGridCursor(0, grid_column::NAME);

  EXPECT_EQ(commands_in(*grid, true),
            (std::vector<int>{tul(id::EditSync), tul(id::ToggleSyncEnabled),
                              tul(id::OpenSourceFolder),
                              tul(id::OpenTargetFolder), tul(id::DeleteSync)}));
  EXPECT_EQ(commands_in(*grid, false),
            (std::vector<int>{tul(id::File_new_Synchronization)}))
      << "Neben den Zeilen gälte das Menü der Zeile mit dem Cursor.";

  activate_menu_item(main_window(), tul(id::ToggleSyncEnabled));
  pump();
  const auto item = Config::instance().find_by_name(FIRST.ToStdWstring());
  ASSERT_TRUE(item.has_value());
  EXPECT_FALSE(item->enabled())
      << "Aktiv im Kontextmenü schaltete die Synchronisation nicht ab.";
  grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  EXPECT_EQ(grid->GetCellValue(0, grid_column::ACTIVE), "")
      << "Die Tabelle zeigt die Synchronisation weiter als aktiv.";

  ModalDialogWatcher::instance().answer(translation::translate("error"),
                                        wxID_OK);
  choose(*grid, id::OpenSourceFolder);
  ASSERT_EQ(ModalDialogWatcher::instance().answered_messages().size(), 1u)
      << "Der fehlende Quellordner wurde nicht gemeldet.";
  EXPECT_TRUE(
      ModalDialogWatcher::instance().answered_messages().front().Contains(
          "gibt-es-nicht"))
      << "Die Meldung nennt den Ordner nicht.";
}

TEST_F(GuiTest,
       TabelleKennzeichnetFehlendeQuelle) // [ViewsTest.md#grid-missing]
{
  const SandboxTree tree(GuiTestSandbox::root() / "fehlt",
                         {{"quelle/bericht.txt", "Bericht"}, {"ziel/", ""}});
  SyncItemInput input{FIRST, tree.path("quelle").string(),
                      tree.path("ziel").string()};
  input.type = SyncItemType::Dir;
  ASSERT_TRUE(add_sync_item(main_window(), input));
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  const wxString not_found = translation::translate("tree_missing");
  pump(MISSING_CHECK_MILLISECONDS);
  EXPECT_EQ(grid->shown(0, grid_column::SOURCE), tree.path("quelle").string())
      << "Eine vorhandene Quelle ist als fehlend gekennzeichnet.";

  std::filesystem::remove_all(tree.path("quelle"));
  std::filesystem::remove_all(tree.path("ziel"));
  EXPECT_TRUE(wait_until(
      [&] { return grid->shown(0, grid_column::SOURCE).Contains(not_found); },
      2 * MISSING_CHECK_MILLISECONDS))
      << "Die gelöschte Quelle ist nicht gekennzeichnet: "
      << grid->shown(0, grid_column::SOURCE);
  EXPECT_TRUE(wait_until(
      [&] {
        return grid->GetCellTextColour(0, grid_column::SOURCE) !=
               grid->GetDefaultCellTextColour();
      },
      MISSING_CHECK_MILLISECONDS))
      << "Die fehlende Quelle ist nicht eingefärbt.";
  EXPECT_EQ(grid->GetCellValue(0, grid_column::SOURCE),
            tree.path("quelle").string())
      << "Die Kennzeichnung steht im Wert der Zelle und würde beim Bearbeiten "
         "gespeichert.";
  EXPECT_EQ(grid->shown(0, grid_column::TARGET), tree.path("ziel").string())
      << "Ein Ziel, das nur noch angelegt werden muss, gilt als fehlend.";

  std::filesystem::create_directories(tree.path("quelle"));
  EXPECT_TRUE(wait_until(
      [&] { return !grid->shown(0, grid_column::SOURCE).Contains(not_found); },
      2 * MISSING_CHECK_MILLISECONDS))
      << "Die Kennzeichnung blieb, obwohl die Quelle wieder da ist.";
}

TEST_F(
    GuiTest,
    AbgelegterOrdnerInTabelleWirdQuelleEinerNeuenSynchronisation) // [ViewsTest.md#grid-drop]
{
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  wxString source = "<kein Dialog>", target = "<kein Dialog>";
  ModalDialogWatcher::instance().expect(
      txt::add_synchronisation(), [&](wxDialog &dialog) {
        source = value_of(find(dialog, ID_SOURCE_DIR_BOX));
        target = value_of(find(dialog, ID_TARGET_DIR_BOX));
        dialog.EndModal(wxID_CANCEL);
      });

  grid->on_dropped(GuiTestSandbox::source_dir().wstring());
  pump();

  EXPECT_EQ(source, GuiTestSandbox::source_dir().string())
      << "Der abgelegte Ordner steht nicht als Quelle im Dialog.";
  EXPECT_EQ(target, "");
}

TEST_F(GuiTest,
       FilterfeldSchraenktDieZeilenDerTabelleEin) // [ViewsTest.md#grid-filter]
{
  const std::filesystem::path root = GuiTestSandbox::root();
  Config::instance().add(SyncItem(FIRST.ToStdWstring(), SyncItemType::Tree,
                                  (root / "Fotos").wstring(),
                                  (root / "ziel-eins").wstring(), L"*"));
  Config::instance().add(SyncItem(SECOND.ToStdWstring(), SyncItemType::Dir,
                                  (root / "briefe").wstring(),
                                  (root / "ziel-zwei").wstring(), L"*"));
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  auto *const filter =
      dynamic_cast<wxTextEntry *>(find(main_window(), tul(id::GridFilter)));
  ASSERT_NE(filter, nullptr) << "Über der Tabelle steht kein Filterfeld.";
  const auto type = [&](const wxString &text) {
    filter->SetValue(text);
    pump();
    return names_in(*grid);
  };

  EXPECT_EQ(type("fotos"), (std::vector<wxString>{FIRST}))
      << "Der Filter fand den Ordner nicht oder achtet auf Groß- und "
         "Kleinschreibung.";
  EXPECT_EQ(type("zweite"), (std::vector<wxString>{SECOND}))
      << "Der Filter fand den Namen nicht.";
  EXPECT_EQ(type(sync_item_type_to_str(SyncItemType::Tree)),
            (std::vector<wxString>{FIRST}))
      << "Der Filter fand den Typ nicht.";
  EXPECT_TRUE(type("gibt-es-nirgends").empty());
  EXPECT_EQ(type(""), (std::vector<wxString>{FIRST, SECOND}))
      << "Das geleerte Feld zeigt nicht wieder alle Zeilen.";
  EXPECT_EQ(Config::instance().syncitems().size(), 2u);
}

TEST_F(
    GuiTest,
    TabelleMerktSichSortierungUndSpaltenbreiten) // [ViewsTest.md#grid-remembered]
{
  constexpr int CHOSEN_WIDTH = 321, OTHER_WINDOW_WIDTH = 1500;
  for (const wxString &name : {SECOND, FIRST})
    Config::instance().add(SyncItem(name.ToStdWstring(), SyncItemType::Tree,
                                    GuiTestSandbox::source_dir().wstring(),
                                    GuiTestSandbox::target_dir().wstring(),
                                    L"*"));
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  grid->sort_by(grid_column::NAME);
  grid->SetColSize(grid_column::SOURCE, CHOSEN_WIDTH);
  wxGridSizeEvent dragged(grid->GetId(), wxEVT_GRID_COL_SIZE, grid,
                          grid_column::SOURCE);
  grid->GetEventHandler()->ProcessEvent(dragged);

  show_view(main_window(), id::View_List);
  show_view(main_window(), id::View_Grid);
  grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);

  EXPECT_EQ(names_in(*grid), (std::vector<wxString>{FIRST, SECOND}))
      << "Die Sortierung ging beim Wechsel der Ansicht verloren.";
  EXPECT_TRUE(grid->GetColLabelValue(grid_column::NAME).EndsWith(L"\u25B2"));
  EXPECT_EQ(grid->GetColSize(grid_column::SOURCE), grid->FromDIP(CHOSEN_WIDTH))
      << "Die gewählte Spaltenbreite ging verloren.";
  const int automatic_target_width = grid->GetColSize(grid_column::TARGET);
  grid->adjust_column_widths(OTHER_WINDOW_WIDTH);
  EXPECT_EQ(grid->GetColSize(grid_column::SOURCE), grid->FromDIP(CHOSEN_WIDTH))
      << "Eine andere Fenstergröße setzte die gewählte Breite zurück.";
  EXPECT_NE(grid->GetColSize(grid_column::TARGET), automatic_target_width)
      << "Die übrigen Spalten passen sich dem Fenster nicht mehr an.";

  wxCommandEvent reset(wxEVT_MENU, tul(id::ResetColumnWidths));
  grid->GetEventHandler()->ProcessEvent(reset);
  grid->adjust_column_widths(OTHER_WINDOW_WIDTH);
  EXPECT_EQ(grid->GetColSize(grid_column::SOURCE),
            grid->GetColSize(grid_column::TARGET))
      << "Das Zurücksetzen gab die Breite nicht an den Automatismus zurück.";
}

TEST_F(
    GuiTest,
    MehrereZeilenDerTabelleWerdenGemeinsamGeschaltetUndGeloescht) // [ViewsTest.md#grid-several]
{
  const wxString middle = "guitest-mitte";
  for (const wxString &name : {FIRST, middle, SECOND})
    Config::instance().add(SyncItem(name.ToStdWstring(), SyncItemType::Tree,
                                    GuiTestSandbox::source_dir().wstring(),
                                    GuiTestSandbox::target_dir().wstring(),
                                    L"*"));
  show_view(main_window(), id::View_Grid);
  GridCtrl *grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  const std::vector<std::wstring> both{FIRST.ToStdWstring(),
                                       SECOND.ToStdWstring()};
  const auto enabled = [](const wxString &name) {
    return Config::instance().find_by_name(name.ToStdWstring())->enabled();
  };
  grid->select(both, both.front());
  ASSERT_EQ(grid->selected_names(), both);
  wxMenu menu;
  grid->fill_context_menu(menu, true);
  menu.SetInvokingWindow(grid);
  menu.UpdateUI();
  menu.SetInvokingWindow(nullptr);
  EXPECT_FALSE(menu.IsEnabled(tul(id::EditSync)))
      << "Bearbeiten ist im Kontextmenü mit mehreren Zeilen wählbar.";
  EXPECT_TRUE(menu.IsEnabled(tul(id::DeleteSync)));
  wxUpdateUIEvent edit_state(tul(id::EditSync)),
      delete_state(tul(id::DeleteSync));
  main_window().ProcessWindowEvent(edit_state);
  main_window().ProcessWindowEvent(delete_state);
  EXPECT_FALSE(edit_state.GetEnabled())
      << "Menü und Werkzeugleiste bearbeiten bei mehreren Zeilen still die mit "
         "dem Cursor.";
  EXPECT_TRUE(delete_state.GetEnabled());

  activate_menu_item(main_window(), tul(id::ToggleSyncEnabled));
  pump();
  EXPECT_FALSE(enabled(FIRST) || enabled(SECOND))
      << "Aktiv schaltete nicht alle ausgewählten Synchronisationen ab.";
  EXPECT_TRUE(enabled(middle))
      << "Eine nicht ausgewählte Synchronisation wurde abgeschaltet.";
  grid = grid_view(main_window());
  ASSERT_NE(grid, nullptr);
  EXPECT_EQ(grid->selected_names(), both)
      << "Die Auswahl ging beim Umschalten verloren.";

  wxGridEvent right_click(grid->GetId(), wxEVT_GRID_CELL_RIGHT_CLICK, grid, 2,
                          grid_column::STATUS);
  grid->GetEventHandler()->ProcessEvent(right_click);
  EXPECT_EQ(grid->selected_names(), both)
      << "Der Rechtsklick auf eine ausgewählte Zeile hob die Auswahl auf.";

  ModalDialogWatcher::instance().answer(
      translation::translate("confirm_delete_title"), wxID_YES);
  activate_menu_item(main_window(), tul(id::DeleteSync));
  pump();
  ASSERT_EQ(ModalDialogWatcher::instance().answered_messages().size(), 1u)
      << "Es wurde nicht genau einmal gefragt.";
  EXPECT_TRUE(
      ModalDialogWatcher::instance().answered_messages().front().Contains("2"))
      << "Die Rückfrage nennt die Anzahl nicht.";
  std::vector<wxString> left;
  for (const SyncItem &item : Config::instance().syncitems())
    left.push_back(item.name());
  EXPECT_EQ(left, (std::vector<wxString>{middle}));
}

TEST_F(
    GuiTest,
    DoppelklickNebenDieZeilenDerListeOeffnetNichts) // [ViewsTest.md#list-clicks]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  ListCtrl *list = sync_item_list();
  ASSERT_NE(list, nullptr);
  ASSERT_TRUE(click_on(*list, 0));
  wxRect row;
  ASSERT_TRUE(list->GetItemRect(0, row));
  const wxPoint beside(row.x + row.width / 2, row.GetBottom() + 3 * row.height);
  ASSERT_LT(beside.y, list->GetClientSize().y)
      << "Die Liste ist zu niedrig für einen Klick unter die Zeilen.";
  const int dialogs_before = ModalDialogWatcher::instance().dialogs_entered();

  ASSERT_TRUE(click_on(*list, beside, true));
  pump();

  EXPECT_EQ(ModalDialogWatcher::instance().dialogs_entered(), dialogs_before)
      << "Ein Doppelklick unter die Zeilen öffnete die zuvor gewählte "
         "Synchronisation.";
}

TEST_F(
    GuiTest,
    UmbenannteSynchronisationBleibtInDerListeAusgewaehlt) // [ViewsTest.md#list-clicks]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  ASSERT_TRUE(
      add_sync_item(main_window(), sandbox_sync(SECOND, SyncItemType::Dir)));
  ListCtrl *list = sync_item_list();
  ASSERT_NE(list, nullptr);
  SyncItemInput renamed = sandbox_sync(FIRST);
  renamed.name = "guitest-umbenannt";
  ModalDialogWatcher::instance().expect(txt::edit_synchronisation(),
                                        fill_sync_item_dialog(renamed));

  ASSERT_TRUE(click_on(*list, 0, true));
  pump();

  ASSERT_TRUE(
      Config::instance().find_by_name(renamed.name.ToStdWstring()).has_value())
      << "Der neue Name kam nicht in die Konfiguration.";
  list = sync_item_list();
  ASSERT_NE(list, nullptr);
  EXPECT_EQ(list->get_selected(), renamed.name.ToStdWstring())
      << "Nach dem Umbenennen ist keine oder eine andere Zeile ausgewählt.";
}

TEST_F(
    GuiTest,
    KontextmenueDerListeRichtetSichNachDemKlickort) // [ViewsTest.md#list-clicks]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  ASSERT_TRUE(
      add_sync_item(main_window(), sandbox_sync(SECOND, SyncItemType::Dir)));
  ListCtrl *list = sync_item_list();
  ASSERT_NE(list, nullptr);
  ASSERT_TRUE(click_on(*list, 0));

  wxListEvent right_click(wxEVT_LIST_ITEM_RIGHT_CLICK, list->GetId());
  right_click.SetEventObject(list);
  right_click.m_itemIndex = 1;
  list->GetEventHandler()->ProcessEvent(right_click);

  EXPECT_EQ(list->get_selected(), SECOND.ToStdWstring())
      << "Das Kontextmenü gälte der zuvor gewählten Zeile statt der "
         "angeklickten.";
  wxMenu on_row, beside;
  list->fill_context_menu(on_row, true);
  list->fill_context_menu(beside, false);
  std::vector<int> commands;
  for (const wxMenuItem *entry : on_row.GetMenuItems())
    if (!entry->IsSeparator())
      commands.push_back(entry->GetId());
  EXPECT_EQ(commands,
            (std::vector<int>{tul(id::EditSync), tul(id::ToggleSyncEnabled),
                              tul(id::OpenSourceFolder),
                              tul(id::OpenTargetFolder), tul(id::DeleteSync),
                              tul(id::MoveSyncUp), tul(id::MoveSyncDown)}))
      << "Die Liste bietet nicht das Menü der Tabelle und das Verschieben.";
  ASSERT_EQ(beside.GetMenuItemCount(), 1u);
  EXPECT_NE(beside.FindItem(tul(id::File_new_Synchronization)), nullptr)
      << "Neben den Zeilen bietet das Menü nicht das Anlegen an.";
}

TEST_F(GuiTest, EntfInDerListeLoeschtNachRueckfrage) // [ViewsTest.md#list-keys]
{
  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  ListCtrl *list = sync_item_list();
  ASSERT_NE(list, nullptr);
  ASSERT_TRUE(click_on(*list, 0));
  ModalDialogWatcher::instance().answer(
      translation::translate("confirm_delete_title"), wxID_YES);

  wxListEvent key(wxEVT_LIST_KEY_DOWN, list->GetId());
  key.SetEventObject(list);
  key.m_code = WXK_DELETE;
  list->GetEventHandler()->ProcessEvent(key);
  pump();

  ASSERT_EQ(ModalDialogWatcher::instance().answered_messages().size(), 1u)
      << "Es wurde ohne Rückfrage gelöscht oder gar nicht gefragt.";
  EXPECT_FALSE(
      Config::instance().find_by_name(FIRST.ToStdWstring()).has_value())
      << "Die Synchronisation steht noch in der Konfiguration.";
}

TEST_F(GuiTest,
       LeertasteUndStrgPfeilWirkenInDerListe) // [ViewsTest.md#list-keys]
{
  for (const wxString &name : {FIRST, SECOND})
    Config::instance().add(SyncItem(name.ToStdWstring(), SyncItemType::Tree,
                                    GuiTestSandbox::source_dir().wstring(),
                                    GuiTestSandbox::target_dir().wstring(),
                                    L"*"));
  main_window().update(); // [GuiTest.md#window-updated]
  ListCtrl *list = sync_item_list();
  ASSERT_NE(list, nullptr);
  ASSERT_TRUE(click_on(*list, 1));

  ASSERT_TRUE(press_key(WXK_SPACE));
  pump();
  EXPECT_FALSE(
      Config::instance().find_by_name(SECOND.ToStdWstring())->enabled())
      << "Die Leertaste hat die Synchronisation nicht ausgeschaltet.";
  EXPECT_FALSE(list->IsItemChecked(1));
  EXPECT_EQ(list->get_selected(), SECOND.ToStdWstring());

  ASSERT_TRUE(press_key(WXK_UP, wxMOD_CONTROL));
  pump();
  std::vector<wxString> order;
  for (const SyncItem &item : Config::instance().syncitems())
    order.push_back(item.name());
  EXPECT_EQ(order, (std::vector<wxString>{SECOND, FIRST}))
      << "Strg+Pfeil nach oben hat nicht verschoben.";
  EXPECT_EQ(list->get_selected(), SECOND.ToStdWstring())
      << "Die verschobene Synchronisation ist nicht mehr ausgewählt.";
}

TEST_F(
    GuiTest,
    OrdnerOeffnenAusDerListeMeldetFehlendenOrdner) // [ViewsTest.md#list-keys]
{
  SyncItemInput missing = sandbox_sync(FIRST, SyncItemType::Dir);
  missing.target = (GuiTestSandbox::root() / "gibt-es-nicht").string();
  ASSERT_TRUE(add_sync_item(main_window(), missing));
  std::filesystem::remove_all(GuiTestSandbox::root() / "gibt-es-nicht");
  ListCtrl *list = sync_item_list();
  ASSERT_NE(list, nullptr);
  ASSERT_TRUE(click_on(*list, 0));
  ModalDialogWatcher::instance().answer(translation::translate("error"),
                                        wxID_OK);

  wxCommandEvent chosen(wxEVT_MENU, tul(id::OpenTargetFolder));
  list->GetEventHandler()->ProcessEvent(chosen);
  pump();

  ASSERT_EQ(ModalDialogWatcher::instance().answered_messages().size(), 1u)
      << "Der fehlende Zielordner wurde nicht gemeldet.";
  EXPECT_TRUE(
      ModalDialogWatcher::instance().answered_messages().front().Contains(
          "gibt-es-nicht"));
}

TEST_F(
    GuiTest,
    AbgelegterOrdnerInDerListeWirdQuelleEinerNeuenSynchronisation) // [ViewsTest.md#grid-drop]
{
  ListCtrl *list = sync_item_list();
  ASSERT_NE(list, nullptr);
  wxString source = "<kein Dialog>";
  ModalDialogWatcher::instance().expect(
      txt::add_synchronisation(), [&](wxDialog &dialog) {
        source = value_of(find(dialog, ID_SOURCE_DIR_BOX));
        dialog.EndModal(wxID_CANCEL);
      });

  list->on_dropped(GuiTestSandbox::source_dir().wstring());
  pump();

  EXPECT_EQ(source, GuiTestSandbox::source_dir().string())
      << "Der abgelegte Ordner steht nicht als Quelle im Dialog.";
}

TEST_F(
    GuiTest,
    OhneSynchronisationErscheintStattDerAnsichtEinHinweis) // [ViewsTest.md#empty-hint]
{
  ASSERT_TRUE(Config::instance().syncitems().empty())
      << "Der Test braucht eine leere Konfiguration.";
  show_view(main_window(), id::View_List);
  ASSERT_TRUE(wait_until([this] {
    const wxWindow *shown = find(main_window(), tul(id::EmptyHint));
    return shown != nullptr && shown->IsShownOnScreen();
  })) << "Ohne Synchronisation erscheint kein Hinweis.";
  wxWindow *hint = find(main_window(), tul(id::EmptyHint));
  EXPECT_FALSE(sync_item_list()->IsShownOnScreen())
      << "Die leere Liste steht neben dem Hinweis.";
  wxString opened = "<kein Dialog>";
  ModalDialogWatcher::instance().expect(txt::add_synchronisation(),
                                        [&opened](wxDialog &dialog) {
                                          opened = dialog.GetTitle();
                                          dialog.EndModal(wxID_CANCEL);
                                        });
  ASSERT_TRUE(click_on(find(*hint, tul(id::File_new_Synchronization))))
      << "Der Hinweis bietet keine Schaltfläche zum Anlegen.";
  pump();
  EXPECT_EQ(opened, txt::add_synchronisation())
      << "Die Schaltfläche öffnete nicht den Dialog zum Anlegen.";

  ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync(FIRST)));
  EXPECT_FALSE(hint->IsShown())
      << "Der Hinweis blieb nach der ersten Synchronisation stehen.";
  EXPECT_TRUE(sync_item_list()->IsShownOnScreen())
      << "Die Liste erschien mit der ersten Synchronisation nicht.";
  for (const id view : {id::View_Grid, id::View_Tree}) {
    show_view(main_window(), view);
    EXPECT_FALSE(find(main_window(), tul(id::EmptyHint))->IsShown())
        << "Der Hinweis erschien in einer anderen Ansicht trotz "
           "Synchronisation.";
  }
  show_view(main_window(), id::View_Grid);
  grid_view(main_window())->SetGridCursor(0, grid_column::NAME);
  ModalDialogWatcher::instance().answer(
      translation::translate("confirm_delete_title"), wxID_YES);
  activate_menu_item(main_window(), tul(id::DeleteSync));
  pump();
  EXPECT_TRUE(find(main_window(), tul(id::EmptyHint))->IsShownOnScreen())
      << "Nach dem Löschen der letzten Synchronisation fehlt der Hinweis.";
  EXPECT_FALSE(grid_view(main_window())->IsShownOnScreen());
}

TEST_F(
    GuiTest,
    ListeZeigtQuelleUndZielUndSchaltetPerHaekchen) // [ViewsTest.md#list-entries]
{
  const SandboxTree tree(
      GuiTestSandbox::root() / "liste",
      {{"Dokumente/bericht.txt", "Bericht"}, {"Sicherung/", ""}});
  SyncItemInput input{FIRST, tree.path("Dokumente").string(),
                      tree.path("Sicherung").string()};
  input.type = SyncItemType::Dir;
  ASSERT_TRUE(add_sync_item(main_window(), input));
  ListCtrl *list = sync_item_list();
  ASSERT_NE(list, nullptr);
  EXPECT_EQ(list->GetItemText(0, ListCtrl::SIDES_COLUMN),
            L"Dokumente \u2192 Sicherung")
      << "Die Liste sagt nicht, woher und wohin.";
  EXPECT_TRUE(list->IsItemChecked(0))
      << "Eine aktive Synchronisation hat kein Häkchen.";

  list->CheckItem(0, false);
  wxListEvent unchecked(wxEVT_LIST_ITEM_UNCHECKED, list->GetId());
  unchecked.SetEventObject(list);
  unchecked.m_itemIndex = 0;
  list->GetEventHandler()->ProcessEvent(unchecked);
  pump();

  const auto item = Config::instance().find_by_name(FIRST.ToStdWstring());
  ASSERT_TRUE(item.has_value());
  EXPECT_FALSE(item->enabled())
      << "Das entfernte Häkchen kam nicht in der Konfiguration an.";
  EXPECT_TRUE(
      list->GetItemText(0, ListCtrl::STATUS_COLUMN).StartsWith(L"\u2013"))
      << "Der Status zeigt das Abschalten nicht: "
      << list->GetItemText(0, ListCtrl::STATUS_COLUMN);

  std::filesystem::remove_all(tree.path("Dokumente"));
  const wxString not_found = translation::translate("tree_missing");
  EXPECT_TRUE(wait_until(
      [&] {
        return list->GetItemText(0, ListCtrl::SIDES_COLUMN).Contains(not_found);
      },
      2 * MISSING_CHECK_MILLISECONDS))
      << "Die gelöschte Quelle ist in der Liste nicht gekennzeichnet: "
      << list->GetItemText(0, ListCtrl::SIDES_COLUMN);
}

TEST_F(
    GuiTest,
    ListeVerschiebtSynchronisationInDerReihenfolge) // [ViewsTest.md#list-order]
{
  for (const wxString &name : {FIRST, SECOND})
    Config::instance().add(SyncItem(name.ToStdWstring(), SyncItemType::Tree,
                                    GuiTestSandbox::source_dir().wstring(),
                                    GuiTestSandbox::target_dir().wstring(),
                                    L"*"));
  show_view(main_window(), id::View_Grid);
  show_view(main_window(), id::View_List);
  ListCtrl *list = sync_item_list();
  ASSERT_NE(list, nullptr);
  ASSERT_TRUE(click_on(*list, 1));
  wxMenu menu;
  list->fill_context_menu(menu, true);
  EXPECT_TRUE(menu.IsEnabled(tul(id::MoveSyncUp)));
  EXPECT_FALSE(menu.IsEnabled(tul(id::MoveSyncDown)))
      << "Die letzte Zeile lässt sich nach unten schieben.";

  wxCommandEvent up(wxEVT_MENU, tul(id::MoveSyncUp));
  list->GetEventHandler()->ProcessEvent(up);
  pump();

  std::vector<wxString> order;
  for (const SyncItem &item : Config::instance().syncitems())
    order.push_back(item.name());
  EXPECT_EQ(order, (std::vector<wxString>{SECOND, FIRST}))
      << "Die Reihenfolge der Abarbeitung hat sich nicht geändert.";
  EXPECT_EQ(list->GetItemText(0), SECOND)
      << "Die Liste zeigt die neue Reihenfolge nicht.";
  EXPECT_EQ(list->get_selected(), SECOND.ToStdWstring())
      << "Die verschobene Synchronisation ist nicht mehr ausgewählt.";
}

TEST_F(
    GuiTest,
    GewaehlteAnsichtWirdFuerDenNaechstenStartGemerkt) // [ViewsTest.md#remembered-view]
{
  show_view(main_window(), id::View_Grid);
  EXPECT_EQ(wxConfig::Get()->Read("/MainWindow/view"), "grid");
  show_view(main_window(), id::View_Tree);
  EXPECT_EQ(wxConfig::Get()->Read("/MainWindow/view"), "tree");
  show_view(main_window(), id::View_List);
  EXPECT_EQ(wxConfig::Get()->Read("/MainWindow/view"), "list");
}

TEST_F(
    GuiTest,
    BaumZeigtDateiUndOrdnerSymbole) // [ViewsTest.md#BaumZeigtDateiUndOrdnerSymbole]
{
  SyncItemInput file_sync = sandbox_sync(FIRST);
  file_sync.source = (GuiTestSandbox::source_dir() / "beispiel.txt").string();
  ASSERT_TRUE(add_sync_item(main_window(), file_sync));
  ASSERT_TRUE(
      add_sync_item(main_window(), sandbox_sync(SECOND, SyncItemType::Dir)));
  show_view(main_window(), id::View_Tree);
  wxTreeCtrl *tree = source_tree(main_window());
  ASSERT_NE(tree, nullptr);

  const wxTreeItemId file = find_tree_item_for_path(
      *tree, GuiTestSandbox::source_dir() / "beispiel.txt");
  const wxTreeItemId folder =
      find_tree_item_for_path(*tree, GuiTestSandbox::source_dir());
  ASSERT_TRUE(file.IsOk()) << "Die Datei fehlt im Baum.";
  ASSERT_TRUE(folder.IsOk()) << "Der Ordner fehlt im Baum.";
  EXPECT_EQ(tree->GetItemImage(file), static_cast<int>(TreeCtrlIcon::File));
  EXPECT_NE(tree->GetItemImage(folder), static_cast<int>(TreeCtrlIcon::File))
      << "Der Ordner trägt das Dateisymbol.";
}

} // namespace guitest

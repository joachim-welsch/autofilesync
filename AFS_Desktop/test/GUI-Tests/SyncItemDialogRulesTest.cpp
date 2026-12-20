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
#include "SyncTemplateDialog.h"
#include <wx/filepicker.h>
#include "EventPump.h"
#include "GuiTestSandbox.h"
#include "ModalDialogWatcher.h"
#include "UserActions.h"
#include "ListCtrl.h"
#include "SyncItemDialog.h"
#include <wx/spinctrl.h>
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

using DialogCheck = std::function<void(wxDialog &)>;

DialogAction inspect_and_cancel(
    DialogCheck check) // [SyncItemDialogRulesTest.md#inspect_and_cancel]
{
  return [check](wxDialog &dialog) {
    if (wait_until([&dialog] { return dialog.IsShownOnScreen(); }))
      check(dialog);
    else
      ADD_FAILURE() << "Der Dialog erschien nicht.";
    dialog.EndModal(wxID_CANCEL);
  };
}

bool ok_enabled(wxDialog &dialog) // [SyncItemDialogRulesTest.md#ok_enabled]
{
  wxWindow *ok = find(dialog, wxID_OK);
  pump();
  return ok != nullptr && ok->IsEnabled();
}

void open_new_sync_item_dialog(MainWindow &window, DialogCheck check)
{
  ModalDialogWatcher::instance().expect(txt::add_synchronisation(),
                                        inspect_and_cancel(std::move(check)));
  activate_menu_item(window, tul(id::File_new_Synchronization));
  pump();
}

} // namespace

TEST_F(GuiTest, OkNurMitQuelleZielTypUndVergleichskriterium)
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    EXPECT_FALSE(ok_enabled(dialog)) << "OK ist ohne Quelle und Ziel aktiv.";
    ASSERT_TRUE(replace_text(find(dialog, ID_SOURCE_DIR_BOX),
                             GuiTestSandbox::source_dir().string()));
    EXPECT_FALSE(ok_enabled(dialog)) << "OK ist ohne Ziel aktiv.";
    ASSERT_TRUE(replace_text(find(dialog, ID_TARGET_DIR_BOX),
                             GuiTestSandbox::target_dir().string()));
    EXPECT_TRUE(ok_enabled(dialog))
        << "OK bleibt trotz Quelle, Ziel, Typ und Datumsvergleich gesperrt.";

    ASSERT_TRUE(set_check_box(find(dialog, ID_COMPARE_DATE_CHECK), false));
    EXPECT_FALSE(ok_enabled(dialog))
        << "OK ist ohne Vergleichskriterium aktiv.";
    ASSERT_TRUE(set_check_box(find(dialog, ID_COMPARE_SIZE_CHECK), true));
    EXPECT_TRUE(ok_enabled(dialog))
        << "OK bleibt mit Größenvergleich gesperrt.";
  });
  EXPECT_TRUE(Config::instance().syncitems().empty());
}

TEST_F(
    GuiTest,
    AbgleichenNimmtKopierenWennZielNeuerZurueck) // [SyncItemDialogRulesTest.md#mode]
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    wxWindow *copy_when_newer = find(dialog, ID_CPY_WHEN_TARGET_NEWER_CHECK);
    ASSERT_TRUE(set_check_box(copy_when_newer, true));

    ASSERT_TRUE(select_radio_button(find(dialog, ID_MODE_TWO_WAY_RADIO)));
    EXPECT_FALSE(copy_when_newer->IsShown())
        << "\"Kopieren wenn Ziel neuer\" bleibt beim Abgleichen sichtbar.";
    EXPECT_FALSE(static_cast<wxCheckBox *>(copy_when_newer)->GetValue())
        << "\"Kopieren wenn Ziel neuer\" bleibt beim Abgleichen gesetzt.";

    ASSERT_TRUE(select_radio_button(find(dialog, ID_MODE_BACKUP_RADIO)));
    EXPECT_TRUE(copy_when_newer->IsShown() && copy_when_newer->IsEnabled())
        << "\"Kopieren wenn Ziel neuer\" kommt mit dem Sichern nicht zurück.";
  });
}

TEST_F(
    GuiTest,
    VerschiebenNimmtLoeschenImZielZurueck) // [SyncItemDialogRulesTest.md#mode]
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    ASSERT_TRUE(select_entry(find(dialog, ID_TYPE_CHOICE),
                             sync_item_type_to_str(SyncItemType::Dir)));
    wxWindow *delete_in_target = find(dialog, ID_DELETE_IN_TARGET_CHECK);
    ASSERT_TRUE(set_check_box(delete_in_target, true));

    ASSERT_TRUE(select_radio_button(find(dialog, ID_MODE_MOVE_RADIO)));
    EXPECT_FALSE(delete_in_target->IsShown())
        << "Löschen im Ziel bleibt beim Verschieben sichtbar.";
    EXPECT_FALSE(static_cast<wxCheckBox *>(delete_in_target)->GetValue())
        << "Löschen im Ziel bleibt beim Verschieben gesetzt.";
    EXPECT_FALSE(find(dialog, ID_TRACK_MOVES_CHECK)->IsShown())
        << "Beim Verschieben werden Optionen des Sicherns angeboten.";

    ASSERT_TRUE(select_radio_button(find(dialog, ID_MODE_BACKUP_RADIO)));
    EXPECT_TRUE(delete_in_target->IsShown() && delete_in_target->IsEnabled())
        << "Löschen im Ziel kommt mit dem Sichern nicht zurück.";
  });
}

TEST_F(GuiTest, EsGiltImmerGenauEineArt) // [SyncItemDialogRulesTest.md#mode]
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    auto *backup =
        static_cast<wxRadioButton *>(find(dialog, ID_MODE_BACKUP_RADIO));
    auto *two_way =
        static_cast<wxRadioButton *>(find(dialog, ID_MODE_TWO_WAY_RADIO));
    auto *move = static_cast<wxRadioButton *>(find(dialog, ID_MODE_MOVE_RADIO));
    EXPECT_TRUE(backup->GetValue() && !two_way->GetValue() && !move->GetValue())
        << "Eine neue Synchronisation ist kein Sichern.";

    ASSERT_TRUE(select_radio_button(two_way));
    EXPECT_TRUE(!backup->GetValue() && !move->GetValue())
        << "Abgleichen wählt die andere Art nicht ab.";
    ASSERT_TRUE(select_radio_button(move));
    EXPECT_TRUE(!backup->GetValue() && !two_way->GetValue())
        << "Verschieben wählt die andere Art nicht ab.";
  });
}

TEST_F(
    GuiTest,
    KopierenWennZielNeuerBrauchtZeitOderGroesse) // [SyncItemDialogRulesTest.md#option-locks]
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    wxWindow *copy_when_newer = find(dialog, ID_CPY_WHEN_TARGET_NEWER_CHECK);
    ASSERT_TRUE(set_check_box(copy_when_newer, true));

    ASSERT_TRUE(set_check_box(find(dialog, ID_COMPARE_DATE_CHECK), false));
    EXPECT_FALSE(copy_when_newer->IsEnabled())
        << "\"Kopieren wenn Ziel neuer\" bleibt ohne Zeit- und Größenvergleich "
           "bedienbar.";
    EXPECT_FALSE(static_cast<wxCheckBox *>(copy_when_newer)->GetValue())
        << "\"Kopieren wenn Ziel neuer\" bleibt ohne Zeit- und Größenvergleich "
           "gesetzt.";

    ASSERT_TRUE(set_check_box(find(dialog, ID_COMPARE_SIZE_CHECK), true));
    EXPECT_TRUE(copy_when_newer->IsEnabled())
        << "\"Kopieren wenn Ziel neuer\" wird mit dem Größenvergleich nicht "
           "wieder frei.";
  });
}

TEST_F(
    GuiTest,
    TypDateiSperrtLoeschenImZiel) // [SyncItemDialogRulesTest.md#option-locks]
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    wxWindow *delete_in_target = find(dialog, ID_DELETE_IN_TARGET_CHECK);
    EXPECT_FALSE(delete_in_target->IsEnabled())
        << "\"Gelöschte Dateien im Ziel löschen\" ist beim Typ Datei "
           "bedienbar.";

    ASSERT_TRUE(select_entry(find(dialog, ID_TYPE_CHOICE),
                             sync_item_type_to_str(SyncItemType::Dir)));
    EXPECT_TRUE(delete_in_target->IsEnabled())
        << "\"Gelöschte Dateien im Ziel löschen\" bleibt beim Typ Verzeichnis "
           "gesperrt.";
    ASSERT_TRUE(set_check_box(delete_in_target, true));

    ASSERT_TRUE(select_entry(find(dialog, ID_TYPE_CHOICE),
                             sync_item_type_to_str(SyncItemType::File)));
    EXPECT_FALSE(static_cast<wxCheckBox *>(delete_in_target)->GetValue())
        << "Der Wechsel zurück zu Datei nimmt die Option nicht zurück.";
  });
}

TEST_F(
    GuiTest,
    StaendeGrenzeNurMitGenerationenprinzipBedienbar) // [SyncItemDialogRulesTest.md#generations-limit]
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    auto *spin =
        dynamic_cast<wxSpinCtrl *>(find(dialog, ID_MAX_GENERATIONS_SPIN));
    ASSERT_NE(spin, nullptr);
    EXPECT_EQ(spin->GetValue(), 0)
        << "Die Vorgabe ist nicht \"alle behalten\".";
    EXPECT_FALSE(spin->IsEnabled())
        << "Die Grenze ist ohne Generationenprinzip bedienbar.";

    ASSERT_TRUE(
        set_check_box(find(dialog, ID_FATHER_SON_PRINCIPLE_CHECK), true));
    EXPECT_TRUE(spin->IsEnabled())
        << "Die Grenze bleibt mit Generationenprinzip gesperrt.";
    EXPECT_TRUE(set_spin_value(spin, 5));
    EXPECT_FALSE(set_spin_value(spin, 1000))
        << "Mehr als 999 Stände wurden angenommen.";
  });
}

TEST_F(
    GuiTest,
    BearbeitenZeigtUndSpeichertDieStaendeGrenze) // [SyncItemDialogRulesTest.md#generations-limit]
{
  SyncItem item(L"guitest-staende", SyncItemType::Dir,
                GuiTestSandbox::source_dir().wstring(),
                GuiTestSandbox::target_dir().wstring(), L"*.*");
  item.father_son_principle(true);
  item.max_generations(3);
  Config::instance().add(item);
  main_window().update(); // [GuiTest.md#window-updated]
  ModalDialogWatcher::instance().expect(
      txt::edit_synchronisation(), [](wxDialog &dialog) {
        auto *spin =
            dynamic_cast<wxSpinCtrl *>(find(dialog, ID_MAX_GENERATIONS_SPIN));
        EXPECT_EQ(spin->GetValue(), 3)
            << "Der Dialog zeigt die gespeicherte Grenze nicht.";
        EXPECT_TRUE(set_spin_value(spin, 8));
        EXPECT_TRUE(click_when_enabled(find(dialog, wxID_OK)));
      });
  ASSERT_TRUE(sync_item_list() != nullptr && click_on(*sync_item_list(), 0));
  activate_menu_item(main_window(), tul(id::EditSync));
  pump();

  EXPECT_EQ(
      Config::instance().find_by_name(L"guitest-staende")->max_generations(),
      8u);
}

TEST_F(
    GuiTest,
    ZeitplanWirdGespeichertUndIstOhneHakenGesperrt) // [SyncItemDialogRulesTest.md#schedule]
{
  SyncItem item(L"guitest-zeitplan", SyncItemType::Dir,
                GuiTestSandbox::source_dir().wstring(),
                GuiTestSandbox::target_dir().wstring(), L"*.*");
  Config::instance().add(item);
  main_window().update(); // [GuiTest.md#window-updated]
  ModalDialogWatcher::instance().expect(
      txt::edit_synchronisation(), [](wxDialog &dialog) {
        EXPECT_TRUE(
            show_notebook_page(dialog, translation::translate("tab_schedule")));
        wxWindow *from_hour = find(dialog, ID_SCHEDULE_FROM_HOUR);
        wxWindow *sunday = find(dialog, ID_SCHEDULE_DAY_LAST);
        EXPECT_FALSE(from_hour->IsEnabled())
            << "Die Zeiten sind ohne Haken bedienbar.";
        EXPECT_FALSE(sunday->IsEnabled())
            << "Die Wochentage sind ohne Haken bedienbar.";
        EXPECT_TRUE(
            set_check_box(find(dialog, ID_SCHEDULE_LIMITED_CHECK), true));
        EXPECT_TRUE(from_hour->IsEnabled())
            << "Die Zeiten bleiben mit Haken gesperrt.";
        EXPECT_TRUE(static_cast<wxCheckBox *>(sunday)->GetValue())
            << "Ein neuer Zeitplan gilt nicht für alle Tage.";
        EXPECT_TRUE(set_spin_value(from_hour, 22));
        EXPECT_TRUE(set_spin_value(find(dialog, ID_SCHEDULE_FROM_MINUTE), 30));
        EXPECT_TRUE(set_spin_value(find(dialog, ID_SCHEDULE_UNTIL_HOUR), 6));
        EXPECT_TRUE(set_check_box(sunday, false));
        EXPECT_TRUE(click_when_enabled(find(dialog, wxID_OK)));
      });
  ASSERT_TRUE(sync_item_list() != nullptr && click_on(*sync_item_list(), 0));
  activate_menu_item(main_window(), tul(id::EditSync));
  pump();

  const Schedule saved =
      Config::instance().find_by_name(L"guitest-zeitplan")->schedule();
  EXPECT_TRUE(saved.limited);
  EXPECT_EQ(saved.from_minute, 22 * 60 + 30);
  EXPECT_EQ(saved.until_minute, 6 * 60);
  EXPECT_FALSE(saved.on(6)) << "Der Sonntag wurde nicht abgewählt.";
  EXPECT_TRUE(saved.on(0));
}

TEST_F(
    GuiTest,
    GroessenfilterWirdGespeichert) // [SyncItemDialogRulesTest.md#size-filter]
{
  SyncItem item(L"guitest-groesse", SyncItemType::Dir,
                GuiTestSandbox::source_dir().wstring(),
                GuiTestSandbox::target_dir().wstring(), L"*.*");
  Config::instance().add(item);
  main_window().update(); // [GuiTest.md#window-updated]
  ModalDialogWatcher::instance().expect(
      txt::edit_synchronisation(), [](wxDialog &dialog) {
        EXPECT_TRUE(show_notebook_page(
            dialog, translation::translate("tab_selection")));
        auto *spin =
            dynamic_cast<wxSpinCtrl *>(find(dialog, ID_MAX_FILE_MB_SPIN));
        EXPECT_EQ(spin->GetValue(), 0)
            << "Die Vorgabe ist nicht \"keine Grenze\".";
        EXPECT_TRUE(set_spin_value(spin, 250));
        EXPECT_TRUE(click_when_enabled(find(dialog, wxID_OK)));
      });
  ASSERT_TRUE(sync_item_list() != nullptr && click_on(*sync_item_list(), 0));
  activate_menu_item(main_window(), tul(id::EditSync));
  pump();

  EXPECT_EQ(Config::instance().find_by_name(L"guitest-groesse")->max_file_mb(),
            250u);
}

TEST_F(
    GuiTest,
    VorlagenSetzenDieEinstellungenIhresFalls) // [SyncItemDialogRulesTest.md#templates]
{
  const wxString source = GuiTestSandbox::source_dir().wstring(),
                 target = GuiTestSandbox::target_dir().wstring();
  const SyncItem backup =
      *sync_template_item(SyncTemplate::Backup, source, target);
  const SyncItem mirror =
      *sync_template_item(SyncTemplate::Mirror, source, target);
  const SyncItem both =
      *sync_template_item(SyncTemplate::BothWays, source, target);

  EXPECT_TRUE(backup.father_son_principle() && backup.max_generations() == 5 &&
              !backup.delete_in_target() && !backup.two_way_sync());
  EXPECT_TRUE(mirror.delete_in_target() && !mirror.father_son_principle() &&
              !mirror.two_way_sync());
  EXPECT_TRUE(both.two_way_sync() && both.track_moves() &&
              both.conflict_copies() && !both.delete_in_target());
  for (const SyncItem &item : {backup, mirror, both}) {
    EXPECT_EQ(item.sync_item_type(), SyncItemType::Tree);
    EXPECT_TRUE(item.compare_items().time() && item.compare_items().size() &&
                !item.compare_items().content());
    EXPECT_TRUE(item.watch_changes());
    EXPECT_FALSE(item.encrypt_target());
  }
  EXPECT_NE(backup.name(), mirror.name());
  EXPECT_FALSE(
      sync_template_item(SyncTemplate::Backup, source, source).has_value())
      << "Quelle und Ziel sind derselbe Ordner.";
  EXPECT_FALSE(sync_template_item(SyncTemplate::Backup, source, wxEmptyString)
                   .has_value());
}

TEST_F(
    GuiTest,
    VorlagenDialogLegtEineSynchronisationAn) // [SyncItemDialogRulesTest.md#templates]
{
  ModalDialogWatcher::instance().expect(
      txt::sync_templates(), [](wxDialog &dialog) {
        EXPECT_TRUE(wait_until([&dialog] { return dialog.IsShownOnScreen(); }));
        EXPECT_TRUE(
            select_radio_option(find(dialog, ID_SYNC_TEMPLATE_RADIO), 1));
        static_cast<wxDirPickerCtrl *>(find(dialog, ID_SYNC_TEMPLATE_SOURCE))
            ->SetPath(GuiTestSandbox::source_dir().wstring());
        static_cast<wxDirPickerCtrl *>(find(dialog, ID_SYNC_TEMPLATE_TARGET))
            ->SetPath(GuiTestSandbox::target_dir().wstring());
        EXPECT_TRUE(click_when_enabled(find(dialog, wxID_OK)));
      });
  activate_menu_item(main_window(), tul(id::File_new_from_template));
  pump();

  const SyncItems items = Config::instance().syncitems();
  ASSERT_EQ(items.size(), 1u)
      << "Die Vorlage hat keine Synchronisation angelegt.";
  EXPECT_TRUE(items[0].delete_in_target())
      << "Es wurde nicht die gewählte Vorlage \"Spiegeln\" angelegt.";
  EXPECT_TRUE(list_shows(items[0].name()))
      << "Die neue Synchronisation fehlt in der Liste.";
}

TEST_F(GuiTest, ZyklusIstAuf1Bis60Begrenzt)
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    auto *spin = dynamic_cast<wxSpinCtrl *>(find(dialog, ID_SYNC_CYCLE_SPIN));
    ASSERT_NE(spin, nullptr);
    EXPECT_EQ(spin->GetMin(), 1);
    EXPECT_EQ(spin->GetMax(), 60);
    EXPECT_EQ(spin->GetValue(), 1) << "Die Vorgabe ist nicht 1 s.";
    EXPECT_FALSE(set_spin_value(spin, 0)) << "0 Sekunden wurden angenommen.";
    EXPECT_FALSE(set_spin_value(spin, 61)) << "61 Sekunden wurden angenommen.";
    EXPECT_TRUE(set_spin_value(spin, 60));
  });
}

TEST_F(
    GuiTest,
    BearbeitenZeigtDieGespeichertenAusschluesseZeilenweise) // [SyncItemDialogRulesTest.md#exclusions-round-trip]
{
  SyncItem item(L"guitest-ausschluesse", SyncItemType::Dir,
                GuiTestSandbox::source_dir().wstring(),
                GuiTestSandbox::target_dir().wstring(), L"*.*");
  Exclusions exclusions;
  exclusions.push_back(L"*.log");
  exclusions.push_back(L"geheim*");
  item.exclusions(exclusions);
  Config::instance().add(item);
  main_window().update(); // [GuiTest.md#window-updated]
  ModalDialogWatcher::instance().expect(
      txt::edit_synchronisation(), inspect_and_cancel([](wxDialog &dialog) {
        ASSERT_TRUE(show_notebook_page(
            dialog, translation::translate("tab_selection")));
        EXPECT_EQ(value_of(find(dialog, ID_EXCLUSIONS_BOX)), "*.log\ngeheim*");
      }));
  ASSERT_TRUE(sync_item_list() != nullptr && click_on(*sync_item_list(), 0));

  activate_menu_item(main_window(), tul(id::EditSync));
  pump();
}

TEST_F(
    GuiTest,
    ZweiWegeSyncSetztUmbenennenErkennenUndZeigtDenHinweis) // [SyncItemDialogRulesTest.md#two-way-implies-moves]
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    ASSERT_TRUE(select_entry(find(dialog, ID_TYPE_CHOICE),
                             sync_item_type_to_str(SyncItemType::Dir)));
    wxWindow *track_moves = find(dialog, ID_TRACK_MOVES_CHECK);
    wxWindow *hint = find(dialog, ID_TWO_WAY_HINT);
    ASSERT_NE(track_moves, nullptr);
    ASSERT_NE(hint, nullptr);
    EXPECT_TRUE(track_moves->IsShown() && track_moves->IsEnabled())
        << "\"Umbenennen und Verschieben erkennen\" ist ohne Zwei-Wege-Sync "
           "nicht bedienbar.";
    EXPECT_FALSE(hint->IsShown())
        << "Der Zwei-Wege-Hinweis erscheint ohne Zwei-Wege-Sync.";

    ASSERT_TRUE(select_radio_button(find(dialog, ID_MODE_TWO_WAY_RADIO)));
    EXPECT_FALSE(track_moves->IsShown())
        << "\"Umbenennen und Verschieben erkennen\" bleibt bei Zwei-Wege-Sync "
           "sichtbar.";
    EXPECT_TRUE(hint->IsShown()) << "Der Zwei-Wege-Hinweis fehlt.";

    ASSERT_TRUE(select_radio_button(find(dialog, ID_MODE_BACKUP_RADIO)));
    EXPECT_TRUE(track_moves->IsShown() && track_moves->IsEnabled())
        << "\"Umbenennen und Verschieben erkennen\" kommt mit dem Sichern "
           "nicht zurück.";
    EXPECT_FALSE(static_cast<wxCheckBox *>(track_moves)->GetValue())
        << "Der Abstecher zum Zwei-Wege-Sync hat die Option des Sicherns "
           "gesetzt.";
    EXPECT_FALSE(hint->IsShown())
        << "Der Zwei-Wege-Hinweis bleibt nach dem Abwählen stehen.";
  });
}

TEST_F(
    GuiTest,
    TypDateiSperrtUmbenennenErkennen) // [SyncItemDialogRulesTest.md#two-way-implies-moves]
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    wxWindow *track_moves = find(dialog, ID_TRACK_MOVES_CHECK);
    EXPECT_FALSE(track_moves->IsEnabled())
        << "\"Umbenennen und Verschieben erkennen\" ist beim Typ Datei "
           "bedienbar.";

    ASSERT_TRUE(select_entry(find(dialog, ID_TYPE_CHOICE),
                             sync_item_type_to_str(SyncItemType::Tree)));
    EXPECT_TRUE(track_moves->IsEnabled())
        << "\"Umbenennen und Verschieben erkennen\" bleibt beim Typ "
           "Verzeichnisbaum gesperrt.";
  });
}

TEST_F(
    GuiTest,
    NurZweiWegeSyncGibtKonfliktkopienFrei) // [SyncItemDialogRulesTest.md#conflict-copies]
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    wxWindow *conflict_copies = find(dialog, ID_CONFLICT_COPIES_CHECK);
    ASSERT_NE(conflict_copies, nullptr);
    EXPECT_FALSE(conflict_copies->IsShown())
        << "\"Bei Konflikten beide Fassungen behalten\" wird ohne "
           "Zwei-Wege-Sync angeboten.";
    EXPECT_TRUE(static_cast<wxCheckBox *>(conflict_copies)->GetValue())
        << "Die Option ist nicht voreingestellt.";

    ASSERT_TRUE(select_radio_button(find(dialog, ID_MODE_TWO_WAY_RADIO)));
    EXPECT_TRUE(conflict_copies->IsShown() && conflict_copies->IsEnabled())
        << "Zwei-Wege-Sync gibt die Option nicht frei.";
    ASSERT_TRUE(set_check_box(conflict_copies, false));

    ASSERT_TRUE(select_radio_button(find(dialog, ID_MODE_BACKUP_RADIO)));
    EXPECT_FALSE(conflict_copies->IsShown());
    EXPECT_FALSE(static_cast<wxCheckBox *>(conflict_copies)->GetValue())
        << "Das Ausblenden darf den Wert nicht zurücksetzen.";
  });
}

TEST_F(
    GuiTest,
    AenderungenSofortUebernehmenIstFuerNeueSynchronisationenVoreingestellt) // [SyncItemDialogRulesTest.md#watch-changes]
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    wxWindow *watch = find(dialog, ID_WATCH_CHANGES_CHECK);
    ASSERT_NE(watch, nullptr);
    EXPECT_TRUE(watch->IsEnabled());
    EXPECT_TRUE(static_cast<wxCheckBox *>(watch)->GetValue())
        << "Eine neue Synchronisation soll Änderungen sofort übernehmen.";
  });
}

TEST_F(
    GuiTest,
    SymbolischeLinksStehenAufWieBisherUndSindBeimTypDateiGesperrt) // [SyncItemDialogRulesTest.md#symlink-mode]
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    wxChoice *links =
        dynamic_cast<wxChoice *>(find(dialog, ID_SYMLINK_MODE_CHOICE));
    ASSERT_NE(links, nullptr);
    EXPECT_EQ(links->GetStringSelection(),
              wxString(symlink_mode_to_str(SymlinkMode::FileContent)))
        << "Eine neue Synchronisation soll Links wie bisher behandeln.";
    EXPECT_EQ(links->GetCount(), 3u);
    EXPECT_FALSE(links->IsEnabled())
        << "Beim Typ Datei gibt es nichts zu wählen: der benannten Datei wird "
           "immer gefolgt.";
    EXPECT_FALSE(find(dialog, ID_SYMLINK_HINT)->IsShown())
        << "Die Standardeinstellung braucht keinen Hinweis.";

    ASSERT_TRUE(select_entry(find(dialog, ID_TYPE_CHOICE),
                             sync_item_type_to_str(SyncItemType::Tree)));
    EXPECT_TRUE(links->IsEnabled());
    ASSERT_TRUE(select_entry(links, symlink_mode_to_str(SymlinkMode::AsLink)));
    EXPECT_TRUE(find(dialog, ID_SYMLINK_HINT)->IsShown())
        << "Der Hinweis zu Zielen ohne Links fehlt.";

    ASSERT_TRUE(select_entry(find(dialog, ID_TYPE_CHOICE),
                             sync_item_type_to_str(SyncItemType::File)));
    EXPECT_EQ(links->GetStringSelection(),
              wxString(symlink_mode_to_str(SymlinkMode::FileContent)))
        << "Der Wechsel zu Datei nimmt die Auswahl nicht zurück.";
  });
}

TEST_F(
    GuiTest,
    DemLinkFolgenSperrtZweiWegeSyncUndVerschieben) // [SyncItemDialogRulesTest.md#symlink-mode]
{
  open_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    ASSERT_TRUE(select_entry(find(dialog, ID_TYPE_CHOICE),
                             sync_item_type_to_str(SyncItemType::Tree)));
    auto *links = static_cast<wxChoice *>(find(dialog, ID_SYMLINK_MODE_CHOICE));
    wxWindow *two_way = find(dialog, ID_MODE_TWO_WAY_RADIO);
    wxWindow *move = find(dialog, ID_MODE_MOVE_RADIO);
    wxWindow *lock_hint = find(dialog, ID_MODE_LOCK_HINT);
    EXPECT_FALSE(lock_hint->IsShown())
        << "Der Sperrhinweis erscheint ohne Sperre.";

    ASSERT_TRUE(select_entry(links, symlink_mode_to_str(SymlinkMode::Follow)));

    EXPECT_FALSE(two_way->IsEnabled())
        << "Zwei-Wege-Sync bleibt neben \"dem Link folgen\" bedienbar.";
    EXPECT_FALSE(move->IsEnabled())
        << "Verschieben bleibt neben \"dem Link folgen\" bedienbar.";
    EXPECT_TRUE(lock_hint->IsShown())
        << "Der Hinweis, warum die Arten gesperrt sind, fehlt.";

    ASSERT_TRUE(select_entry(links, symlink_mode_to_str(SymlinkMode::AsLink)));

    EXPECT_TRUE(two_way->IsEnabled())
        << "Zwei-Wege-Sync wird mit \"als Verweis\" nicht wieder frei.";
    EXPECT_TRUE(move->IsEnabled());
    EXPECT_FALSE(lock_hint->IsShown())
        << "Der Sperrhinweis bleibt nach dem Freigeben stehen.";

    ASSERT_TRUE(select_radio_button(two_way));
    EXPECT_EQ(links->GetCount(), 2u)
        << "\"Dem Link folgen\" wird beim Abgleichen angeboten.";
    EXPECT_EQ(links->GetStringSelection(),
              wxString(symlink_mode_to_str(SymlinkMode::AsLink)))
        << "Der Wechsel der Art ändert die gewählte Behandlung.";
    ASSERT_TRUE(select_radio_button(find(dialog, ID_MODE_BACKUP_RADIO)));
    EXPECT_EQ(links->GetCount(), 3u)
        << "\"Dem Link folgen\" kommt mit dem Sichern nicht zurück.";
  });
}

} // namespace guitest

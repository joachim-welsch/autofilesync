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
#include "SyncActions.h"
#include "UserActions.h"
#include "EncryptionKeyDialog.h"
#include "RestoreTreeDialog.h"
#include <wx/filepicker.h>
#include "ListCtrl.h"
#include "SyncItemDialog.h"
#include <filesystem>
#include <UtilitiesConfig.h>
import afs_desktop.text_resources;
import afs_desktop.id;
import afs_desktop.utilwx;
import afs_core.age;
import afs_core.config;
import afs_core.encryption_key;
import afs_core.target_encryption;
import utilities.translation;

using namespace AFS_Core;

using utilwx::tul;

namespace guitest {
namespace {

class RestoredKey { // [EncryptionTest.md#RestoredKey]
  RestoredSettings settings_;

public:
  RestoredKey() { std::filesystem::remove(encryption_key::identity_file()); }
  ~RestoredKey() { std::filesystem::remove(encryption_key::identity_file()); }
};

bool shown(wxDialog &dialog)
{
  return wait_until([&dialog] { return dialog.IsShownOnScreen(); });
}

DialogAction keep_key_and_confirm() // [EncryptionTest.md#keep_key_and_confirm]
{
  return [](wxDialog &dialog) {
    EXPECT_TRUE(shown(dialog));
    EXPECT_TRUE(value_of(find(dialog, ID_ENCRYPTION_KEY_BOX))
                    .StartsWith("AGE-SECRET-KEY-1"))
        << "Der Dialog zeigt keinen Schlüssel.";
    pump();
    EXPECT_FALSE(find(dialog, wxID_OK)->IsEnabled())
        << "OK ist bedienbar, bevor der Schlüssel als aufbewahrt bestätigt "
           "ist.";
    EXPECT_TRUE(
        set_check_box(find(dialog, ID_ENCRYPTION_KEY_KEPT_CHECK), true));
    if (!click_when_enabled(find(dialog, wxID_OK)))
      dialog.EndModal(wxID_CANCEL);
  };
}

void in_new_sync_item_dialog(MainWindow &window, const DialogAction &check)
{
  ModalDialogWatcher::instance().expect(
      txt::add_synchronisation(), [check](wxDialog &dialog) {
        if (shown(dialog) && show_notebook_page(dialog, translation::translate(
                                                            "tab_protection")))
          check(dialog);
        else
          ADD_FAILURE() << "Der Dialog oder der Reiter Schutz erschien nicht.";
        dialog.EndModal(wxID_CANCEL);
      });
  activate_menu_item(window, tul(id::File_new_Synchronization));
  pump();
}

bool checked(wxDialog &dialog, wxWindowID id)
{
  return static_cast<wxCheckBox *>(find(dialog, id))->GetValue();
}

} // namespace

TEST_F(
    GuiTest,
    ErstesVerschluesselnZeigtDenSchluesselUndVerlangtDieBestaetigung) // [EncryptionTest.md#first-key]
{
  const RestoredKey restored;
  ASSERT_FALSE(encryption_key::recipient().has_value());
  in_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    ModalDialogWatcher::instance().expect(txt::encryption_key(),
                                          keep_key_and_confirm());
    EXPECT_TRUE(set_check_box(find(dialog, ID_ENCRYPT_TARGET_CHECK), true));
    pump();
    EXPECT_TRUE(checked(dialog, ID_ENCRYPT_TARGET_CHECK))
        << "Die Option wurde trotz bestätigtem Schlüssel zurückgenommen.";
  });

  ASSERT_TRUE(encryption_key::identity().has_value())
      << "Es wurde kein Schlüssel angelegt.";
  EXPECT_EQ(encryption_key::recipient(),
            age::recipient_of(*encryption_key::identity()));
}

TEST_F(
    GuiTest,
    AbgebrochenerSchluesselDialogNimmtVerschluesselnZurueck) // [EncryptionTest.md#cancelled-key]
{
  const RestoredKey restored;
  in_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    ModalDialogWatcher::instance().expect(txt::encryption_key(),
                                          [](wxDialog &key_dialog) {
                                            EXPECT_TRUE(shown(key_dialog));
                                            key_dialog.EndModal(wxID_CANCEL);
                                          });
    set_check_box(find(dialog, ID_ENCRYPT_TARGET_CHECK),
                  true); // [EncryptionTest.md#cancelled-key]
    pump();
    EXPECT_FALSE(checked(dialog, ID_ENCRYPT_TARGET_CHECK))
        << "Die Option blieb gesetzt, obwohl der Schlüssel nicht bestätigt "
           "wurde.";
  });
}

TEST_F(GuiTest,
       VerschluesselnSperrtWasNichtDazuPasst) // [EncryptionTest.md#locks]
{
  const RestoredKey restored;
  ASSERT_TRUE(encryption_key::create());
  in_new_sync_item_dialog(main_window(), [](wxDialog &dialog) {
    ASSERT_TRUE(select_entry(find(dialog, ID_TYPE_CHOICE),
                             sync_item_type_to_str(SyncItemType::Dir)));
    ASSERT_TRUE(set_check_box(find(dialog, ID_COMPARE_CONTENT_CHECK), true));
    EXPECT_FALSE(find(dialog, ID_ENCRYPT_HINT)->IsShown());

    ASSERT_TRUE(set_check_box(find(dialog, ID_ENCRYPT_TARGET_CHECK), true))
        << "Mit vorhandenem Schlüssel darf kein Dialog dazwischenkommen.";
    pump();

    EXPECT_TRUE(find(dialog, ID_ENCRYPT_HINT)->IsShown())
        << "Der Hinweis zur Verschlüsselung fehlt.";
    EXPECT_FALSE(find(dialog, ID_MODE_TWO_WAY_RADIO)->IsEnabled())
        << "Zwei-Wege bleibt mit Verschlüsselung wählbar.";
    EXPECT_TRUE(find(dialog, ID_MODE_LOCK_HINT)->IsShown())
        << "Der Hinweis, warum Zwei-Wege gesperrt ist, fehlt.";
    EXPECT_FALSE(find(dialog, ID_TRACK_MOVES_CHECK)->IsEnabled())
        << "Umbenennen erkennen bleibt mit Verschlüsselung wählbar.";
    EXPECT_FALSE(find(dialog, ID_COMPARE_CONTENT_CHECK)->IsEnabled())
        << "Der Inhaltsvergleich bleibt mit Verschlüsselung wählbar.";
    EXPECT_FALSE(checked(dialog, ID_COMPARE_CONTENT_CHECK));
    EXPECT_TRUE(checked(dialog, ID_COMPARE_DATE_CHECK))
        << "Der Zeitvergleich wurde nicht gesetzt.";
    EXPECT_TRUE(checked(dialog, ID_COMPARE_SIZE_CHECK))
        << "Der Größenvergleich wurde nicht gesetzt.";

    ASSERT_TRUE(set_check_box(find(dialog, ID_ENCRYPT_TARGET_CHECK), false));
    pump();
    EXPECT_TRUE(find(dialog, ID_MODE_TWO_WAY_RADIO)->IsEnabled())
        << "Zwei-Wege bleibt nach dem Abwählen gesperrt.";
    EXPECT_FALSE(find(dialog, ID_MODE_LOCK_HINT)->IsShown());
    ASSERT_TRUE(select_radio_button(find(dialog, ID_MODE_TWO_WAY_RADIO)));
    EXPECT_FALSE(find(dialog, ID_ENCRYPT_TARGET_CHECK)->IsEnabled())
        << "Verschlüsseln bleibt bei Zwei-Wege wählbar.";
    EXPECT_TRUE(find(dialog, ID_ENCRYPT_LOCK_HINT)->IsShown())
        << "Der Hinweis, warum Verschlüsseln gesperrt ist, fehlt.";
    EXPECT_TRUE(find(dialog, ID_COMPARE_CONTENT_CHECK)->IsEnabled());
  });
}

TEST_F(
    GuiTest,
    VerschluesselteSynchronisationLegtAgeDateienInsZiel) // [EncryptionTest.md#end-to-end]
{
  const RestoredKey restored;
  ASSERT_TRUE(encryption_key::create());
  const SandboxTree tree(
      GuiTestSandbox::root() / "verschluesselt",
      {{"quelle/brief.txt", "streng geheim"}, {"ziel/", ""}});
  SyncItem item(L"guitest-verschluesselt", SyncItemType::Dir,
                tree.path("quelle").wstring(), tree.path("ziel").wstring(),
                L"*.*");
  item.encrypt_target(true);
  Config::instance().add(item);
  main_window().update(); // [GuiTest.md#window-updated]

  ASSERT_TRUE(sync_once(main_window()))
      << "Die Synchronisation ist nicht zu Ende gelaufen.";

  EXPECT_TRUE(target_encryption::encrypted_file(tree.path("ziel/brief.txt")))
      << "Die Datei liegt unverschlüsselt im Ziel.";
  EXPECT_EQ(tree.read("ziel/brief.txt").find("geheim"), std::string::npos);
  ASSERT_EQ(target_encryption::decrypt_file(tree.path("ziel/brief.txt"),
                                            tree.path("offen.txt")),
            age::Result::OK);
  EXPECT_EQ(tree.read("offen.txt"), "streng geheim");
}

TEST_F(GuiTest, MenueZeigtDenVorhandenenSchluessel) // [EncryptionTest.md#menu]
{
  const RestoredKey restored;
  ASSERT_TRUE(encryption_key::create());
  const wxString identity = wxString::FromUTF8(*encryption_key::identity());
  ModalDialogWatcher::instance().expect(
      txt::encryption_key(), [identity](wxDialog &dialog) {
        EXPECT_TRUE(shown(dialog));
        EXPECT_EQ(value_of(find(dialog, ID_ENCRYPTION_KEY_BOX)), identity);
        dialog.EndModal(wxID_CANCEL);
      });

  activate_menu_item(main_window(), tul(id::EditEncryptionKey));
  pump();

  EXPECT_EQ(wxString::FromUTF8(*encryption_key::identity()), identity)
      << "Das Öffnen des Dialogs hat den Schlüssel verändert.";
}

TEST_F(
    GuiTest,
    VerschluesseltesZielWirdGanzZurueckgeholt) // [EncryptionTest.md#restore-tree]
{
  const RestoredKey restored;
  ASSERT_TRUE(encryption_key::create());
  const SandboxTree tree(GuiTestSandbox::root() / "zurueckholen",
                         {{"quelle/brief.txt", "streng geheim"},
                          {"quelle/sub/tief.txt", "auch geheim"},
                          {"ziel/", ""}});
  SyncItem item(L"guitest-zurueckholen", SyncItemType::Tree,
                tree.path("quelle").wstring(), tree.path("ziel").wstring(),
                L"*");
  item.encrypt_target(true);
  Config::instance().add(item);
  main_window().update(); // [GuiTest.md#window-updated]
  ASSERT_TRUE(sync_once(main_window()))
      << "Die Synchronisation ist nicht zu Ende gelaufen.";
  ASSERT_TRUE(
      target_encryption::encrypted_file(tree.path("ziel/sub/tief.txt")));
  const wxString target = tree.path("ziel").wstring(),
                 back = tree.path("zurueck").wstring();
  ModalDialogWatcher::instance().expect(txt::restore_tree(), [target, back](
                                                                 wxDialog
                                                                     &dialog) {
    EXPECT_TRUE(shown(dialog));
    EXPECT_EQ(static_cast<wxComboBox *>(find(dialog, ID_RESTORE_TREE_ENCRYPTED))
                  ->GetValue(),
              target)
        << "Das verschlüsselte Ziel der Synchronisation ist nicht "
           "vorgeschlagen.";
    static_cast<wxDirPickerCtrl *>(find(dialog, ID_RESTORE_TREE_DESTINATION))
        ->SetPath(back);
    EXPECT_TRUE(click_when_enabled(find(dialog, ID_RESTORE_TREE_START)));
    auto *state =
        static_cast<wxStaticText *>(find(dialog, ID_RESTORE_TREE_STATE));
    const wxString done =
        translation::translate("restore_tree_done", {L"2", L"0", L"0"});
    EXPECT_TRUE(wait_until([&] { return state->GetLabel() == done; }, 15000))
        << "Der Dialog meldet: " << state->GetLabel();
    EXPECT_TRUE(find(dialog, ID_RESTORE_TREE_START)->IsEnabled())
        << "Nach dem Lauf bleibt der Dialog gesperrt.";
    dialog.EndModal(wxID_CANCEL);
  });

  activate_menu_item(main_window(), tul(id::RestoreEncryptedTarget));
  pump();

  EXPECT_EQ(tree.read("zurueck/brief.txt"), "streng geheim");
  EXPECT_EQ(tree.read("zurueck/sub/tief.txt"), "auch geheim");
}
} // namespace guitest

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
#include "UserActions.h"
#include "DevicesDialog.h"
#include "PairComputerDialog.h"
#include "SshDirDialog.h"
#include <wx/listctrl.h>
#include <UtilitiesConfig.h>
import afs_desktop.id;
import afs_desktop.text_resources;
import afs_desktop.utilwx;
import afs_core.config;
import afs_core.device_identity;
import afs_core.device_link;
import afs_core.device_pairing;
import afs_core.peer_client;
import afs_core.peer_server;
import utilities.translation;

using namespace AFS_Core;
using utilwx::tul;

namespace guitest {
namespace {

std::filesystem::path
other_identity_dir() // [PairComputerTest.md#other-computer]
{
  return GuiTestSandbox::root() / "other-computer";
}

std::string own_place()
{
  return "127.0.0.1:" + std::to_string(DeviceLink::instance().port());
}

std::string own_code()
{
  return pairing_code(DeviceLink::instance().pairing().token());
}

wxString status_of(wxDialog &dialog)
{
  wxString text =
      dynamic_cast<wxStaticText &>(*find(dialog, ID_PAIRCOMPUTER_STATUS))
          .GetLabel();
  text.Replace(
      "\n",
      " "); // [PairComputerTest.md#status_of] the dialog wraps long messages
  return text;
}

class PairComputerTest
    : public GuiTest { // [PairComputerTest.md#PairComputerTest]
protected:
  void TearDown() override
  {
    DeviceLink::instance().stop();
    for (const Device &device :
         Config::instance().devices_of(DeviceKind::Computer)) {
      Config::instance().remove_device(device.id);
      peer::forget(device.id);
    }
    Config::instance().erase_by_name(L"guitest-rechner");
    peer::use_identity_dir({});
    std::error_code ignored;
    std::filesystem::remove_all(other_identity_dir(), ignored);
    GuiTest::TearDown();
  }

  std::string pair_other_computer() // [PairComputerTest.md#other-computer]
  {
    EXPECT_TRUE(DeviceLink::instance().start(DeviceLink::default_dir()));
    const std::string code = pairing_code(DeviceLink::instance().offer().token);
    peer::use_identity_dir(other_identity_dir());
    EXPECT_EQ(peer::pair_with(code, own_place()).result,
              peer::PairResult::Paired);
    DeviceLink::instance().take_paired();
    return computer_id(DeviceLink::instance().fingerprint());
  }
};

} // namespace

TEST_F(
    PairComputerTest,
    RechnerVerbindenZeigtCodeUndNimmtKopplungAn) // [PairComputerTest.md#pairing]
{
  ModalDialogWatcher::instance().expect(
      txt::connect_computer(), [](wxDialog &dialog) {
        DeviceLink &link = DeviceLink::instance();
        ASSERT_TRUE(link.running())
            << "Der Dialog muss die Verbindung für andere Rechner öffnen.";
        ASSERT_TRUE(link.pairing().open())
            << "Mit dem Dialog muss ein Code gültig sein.";
        auto *code = dynamic_cast<wxStaticText *>(
            find(dialog, ID_PAIRCOMPUTER_OWN_CODE));
        ASSERT_NE(code, nullptr);
        EXPECT_EQ(code->GetLabel(),
                  wxString::FromUTF8(grouped_code(own_code())))
            << "Der Dialog zeigt nicht den Code, den der Rechner annimmt.";
        EXPECT_EQ(status_of(dialog),
                  translation::translate("pair_computer_waiting"));
        peer::use_identity_dir(other_identity_dir());
        EXPECT_EQ(peer::pair_with(own_code(), own_place()).result,
                  peer::PairResult::Paired);
        EXPECT_TRUE(wait_until([&] {
          return status_of(dialog) ==
                 translation::translate(
                     "pair_done",
                     {wxString::FromUTF8(pc_name()).ToStdWstring()});
        })) << "Der Dialog meldet den verbundenen Rechner nicht: "
            << status_of(dialog);
        EXPECT_FALSE(find(dialog, ID_PAIRCOMPUTER_CONNECT)->IsEnabled())
            << "Nach dem Verbinden gibt es nichts mehr einzutippen.";
        dialog.EndModal(wxID_CLOSE);
      });
  ModalDialogWatcher::instance().answer(
      translation::translate("title_computer_connected"), wxID_NO);

  activate_menu_item(main_window(), tul(id::File_connect_computer));
  pump();

  const Devices computers = Config::instance().devices_of(DeviceKind::Computer);
  EXPECT_FALSE(computers.empty())
      << "Der Rechner kam nicht in die Konfiguration.";
  ASSERT_EQ(ModalDialogWatcher::instance().answered_messages().size(), 1u)
      << "Nach dem Verbinden muss das Einrichten angeboten werden.";
  EXPECT_FALSE(DeviceLink::instance().pairing().open())
      << "Nach dem Dialog darf kein Code mehr gültig sein.";
  EXPECT_TRUE(DeviceLink::instance().running())
      << "Mit einem verbundenen Rechner bleibt die Verbindung offen.";
}

TEST_F(
    PairComputerTest,
    DialogOhneRechnerSchliesstDieVerbindungWieder) // [PairComputerTest.md#no-port-without-computer]
{
  ModalDialogWatcher::instance().expect(
      txt::connect_computer(), [](wxDialog &dialog) {
        EXPECT_TRUE(DeviceLink::instance().running());
        dialog.EndModal(wxID_CLOSE);
      });

  activate_menu_item(main_window(), tul(id::File_connect_computer));
  pump();

  EXPECT_FALSE(DeviceLink::instance().running())
      << "Ohne verbundenen Rechner darf kein Port offen bleiben.";
}

TEST_F(PairComputerTest,
       EingabefehlerWerdenErklaert) // [PairComputerTest.md#mistakes]
{
  ModalDialogWatcher::instance().expect(
      txt::connect_computer(), [](wxDialog &dialog) {
        ASSERT_TRUE(
            replace_text(find(dialog, ID_PAIRCOMPUTER_OTHER_CODE), "abc"));
        ASSERT_TRUE(click_when_enabled(find(dialog, ID_PAIRCOMPUTER_CONNECT)));
        EXPECT_TRUE(wait_until([&] {
          return status_of(dialog) ==
                 translation::translate("pair_computer_code_incomplete");
        })) << status_of(dialog);
        ASSERT_TRUE(
            replace_text(find(dialog, ID_PAIRCOMPUTER_OTHER_CODE),
                         wxString::FromUTF8(grouped_code(own_code())).Lower()));
        ASSERT_TRUE(replace_text(find(dialog, ID_PAIRCOMPUTER_ADDRESS),
                                 wxString::FromUTF8(own_place())));
        ASSERT_TRUE(click_when_enabled(find(dialog, ID_PAIRCOMPUTER_CONNECT)));
        EXPECT_TRUE(wait_until([&] {
          return status_of(dialog) ==
                 translation::translate("pair_computer_same");
        })) << "Der eigene Code muss als solcher erkannt werden: "
            << status_of(dialog);
        EXPECT_TRUE(DeviceLink::instance().pairing().open())
            << "Der eigene Code darf dabei nicht verbraucht werden.";
        dialog.EndModal(wxID_CLOSE);
      });

  activate_menu_item(main_window(), tul(id::File_connect_computer));
  pump();

  EXPECT_TRUE(Config::instance().devices_of(DeviceKind::Computer).empty());
}

TEST_F(PairComputerTest,
       GeraetelisteNenntDenRechnerUndTrenntIhn) // [PairComputerTest.md#devices]
{
  const std::string id = pair_other_computer();
  ModalDialogWatcher::instance().expect(txt::devices(), [&](wxDialog &dialog) {
    auto *list = dynamic_cast<wxListCtrl *>(find(dialog, ID_DEVICES_LIST));
    ASSERT_NE(list, nullptr);
    ASSERT_EQ(list->GetItemCount(), 2) << "Beide Seiten der Kopplung liegen in "
                                          "diesem Test in einer Konfiguration.";
    EXPECT_EQ(list->GetItemText(0, 2),
              translation::translate("device_kind_computer"));
    EXPECT_TRUE(click_on(*list, 0));
    EXPECT_TRUE(click_when_enabled(find(dialog, ID_DEVICES_UNPAIR)));
    EXPECT_TRUE(wait_until([&] { return list->GetItemCount() == 1; }))
        << "Der Rechner wurde nicht getrennt.";
    dialog.EndModal(wxID_CLOSE);
  });
  ModalDialogWatcher::instance().answer(
      translation::translate("confirm_delete_title"), wxID_YES);

  activate_menu_item(main_window(), tul(id::EditDevices));
  pump();

  ASSERT_EQ(ModalDialogWatcher::instance().answered_messages().size(), 1u)
      << "Das Trennen muss nachfragen.";
  EXPECT_EQ(Config::instance().devices_of(DeviceKind::Computer).size(), 1u);
  static_cast<void>(id);
}

TEST_F(
    PairComputerTest,
    OrdnerdialogZeigtDieOrdnerDesAnderenRechners) // [PairComputerTest.md#folders]
{
  const std::string id = pair_other_computer();
  const SandboxTree tree(GuiTestSandbox::root() / "rechner-ordner",
                         {{"dort/unter/drin.txt", "drin"}});
  const auto account = Config::instance().find_ssh_account_by_name(id);
  ASSERT_TRUE(account.has_value());
  ModalDialogWatcher::instance().expect(
      txt::computer_dir(), [&](wxDialog &dialog) {
        auto *list = dynamic_cast<wxListCtrl *>(find(dialog, ID_SSH_DIR_LIST));
        ASSERT_NE(list, nullptr);
        EXPECT_TRUE(wait_until([&] {
          return list->FindItem(-1, "[unter]") != wxNOT_FOUND;
        })) << "Der Ordner des anderen Rechners erscheint nicht.";
        ASSERT_TRUE(click_when_enabled(find(dialog, ID_SSH_DIR_HOME_BUTTON)));
        EXPECT_TRUE(wait_until([&] {
          return value_of(find(dialog, ID_SSH_DIR_PATH_BOX)) ==
                 wxString::FromUTF8(peer::home(*account));
        })) << "Die Schaltfläche führt nicht ins Benutzerverzeichnis des "
               "anderen Rechners: "
            << value_of(find(dialog, ID_SSH_DIR_PATH_BOX));
        dialog.EndModal(wxID_CANCEL);
      });

  SshDirDialog dialog(
      &main_window(), txt::computer_dir(), *account,
      wxString::FromUTF8(peer_server::remote_path(tree.path("dort"))));
  dialog.ShowModal();
}

TEST_F(PairComputerTest,
       SynchronisationKopiertAufDenAnderenRechner) // [PairComputerTest.md#sync]
{
  const std::string id = pair_other_computer();
  const SandboxTree tree(GuiTestSandbox::root() / "rechner-sync",
                         {{"hier/bericht.txt", "Bericht"}, {"dort/", ""}});
  SyncItemInput input{
      "guitest-rechner", tree.path("hier").string(),
      wxString::FromUTF8(id + ":" +
                         peer_server::remote_path(tree.path("dort")))};
  input.type = SyncItemType::Dir;
  ASSERT_TRUE(add_sync_item(main_window(), input))
      << "Die Synchronisation wurde nicht angelegt.";

  ASSERT_TRUE(sync_once(main_window()))
      << "Die Synchronisation ist nicht zu Ende gelaufen.";

  EXPECT_EQ(tree.read("dort/bericht.txt"), "Bericht")
      << "Die Datei kam nicht auf dem anderen Rechner an.";
}

} // namespace guitest

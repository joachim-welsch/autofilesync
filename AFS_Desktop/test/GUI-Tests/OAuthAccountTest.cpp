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
#include "EventPump.h"
#include "ModalDialogWatcher.h"
#include "UserActions.h"
#include "WebDavTestServer.h"
#include "OAuthAccountDialog.h"
#include "SshDirDialog.h"
#include <wx/listctrl.h>
#include <memory>
#include <string>
#include <thread>
#include <UtilitiesConfig.h>
import afs_desktop.id;
import afs_desktop.text_resources;
import afs_desktop.utilwx;
import afs_core.config;
import afs_core.google_auth;
import afs_core.http_client;
import utilities.translation;

using namespace AFS_Core;

using utilwx::tul;

namespace guitest {
namespace {

const wxString ACCOUNT_NAME = "guitest-google";
constexpr int LOGIN_TIMEOUT_MILLISECONDS = 10000;

class OAuthAccountTest
    : public GuiTest { // [OAuthAccountTest.md#OAuthAccountTest]
protected:
  google_auth::Settings real_settings_ = google_auth::settings();
  oauth::Settings real_microsoft_settings_ = microsoft_auth::settings();
  oauth::Settings real_dropbox_settings_ = dropbox_auth::settings();
  std::unique_ptr<tu::PythonTestServer> server_;
  std::thread browser_;

  void use_test_server()
  {
    server_ = std::make_unique<tu::GoogleDriveTestServer>();
    google_auth::settings() = {tu::GoogleDriveTestServer::CLIENT_ID,
                               tu::GoogleDriveTestServer::CLIENT_SECRET,
                               server_->url() + "/auth",
                               server_->url() + "/token", server_->url()};
    play_the_browser();
  }

  void use_one_drive_test_server()
  {
    server_ = std::make_unique<tu::OneDriveTestServer>();
    microsoft_auth::settings() = {tu::OneDriveTestServer::CLIENT_ID, "",
                                  server_->url() + "/authorize",
                                  server_->url() + "/token", server_->url()};
    play_the_browser();
  }

  void use_dropbox_test_server()
  {
    server_ = std::make_unique<tu::DropboxTestServer>();
    dropbox_auth::settings() = {tu::DropboxTestServer::APP_KEY,
                                "",
                                server_->url() + "/oauth2/authorize",
                                server_->url() + "/oauth2/token",
                                server_->url() + "/2",
                                server_->url() + "/content/2"};
    play_the_browser();
  }

  void play_the_browser()
  {
    OAuthAccountDialog::open_browser_with(
        [this](const wxString &url) { // [OAuthAccountTest.md#browser]
          browser_ =
              std::thread(tu::visit_like_a_browser, std::string(url.ToUTF8()));
        });
  }

  void TearDown() override
  {
    if (browser_.joinable())
      browser_.join();
    if (const auto account = saved())
      std::ignore = oauth::forget_access_token(
          *account); // [OAuthAccountTest.md#token-forgotten]
    OAuthAccountDialog::open_browser_with(
        [](const wxString &url) { wxLaunchDefaultBrowser(url); });
    google_auth::settings() = real_settings_;
    microsoft_auth::settings() = real_microsoft_settings_;
    dropbox_auth::settings() = real_dropbox_settings_;
    server_.reset();
    GuiTest::TearDown();
  }

  static std::optional<SshAccount> saved()
  {
    return Config::instance().find_ssh_account_by_name(
        ACCOUNT_NAME.ToStdString());
  }
};

} // namespace

TEST_F(OAuthAccountTest, OhneKennungSagtDasProgrammDassGoogleDriveFehlt)
{
  google_auth::settings().client_id.clear();
  ModalDialogWatcher::instance().answer(translation::translate("info"),
                                        wxID_OK);
  activate_menu_item(main_window(), tul(id::File_new_GoogleDriveConnection));
  pump();
  const auto &messages = ModalDialogWatcher::instance().answered_messages();
  ASSERT_EQ(messages.size(), 1u);
  EXPECT_EQ(messages.front(),
            wxString(translation::translate("google_drive_not_configured")));
}

TEST_F(
    OAuthAccountTest,
    AnmeldungImBrowserSpeichertDieVerbindungUndZeigtIhreOrdner) // [OAuthAccountTest.md#login]
{
  use_test_server();
  if (!server_->running())
    GTEST_SKIP() << "Der Google-Drive-Testserver ließ sich nicht starten "
                    "(braucht python3).";
  ModalDialogWatcher::instance().expect(
      txt::add_google_drive_connection(), [](wxDialog &dialog) {
        ASSERT_TRUE(wait_until([&dialog] { return dialog.IsShownOnScreen(); }));
        pump();
        EXPECT_FALSE(find(dialog, wxID_OK)->IsEnabled())
            << "OK ist ohne Anmeldung bedienbar.";
        ASSERT_TRUE(
            replace_text(find(dialog, ID_OAUTH_NAME_BOX), ACCOUNT_NAME));
        ASSERT_TRUE(click_on(find(dialog, ID_OAUTH_LOGIN_BUTTON)));
        EXPECT_TRUE(click_when_enabled(find(dialog, wxID_OK),
                                       LOGIN_TIMEOUT_MILLISECONDS))
            << "Die Anmeldung kam nicht an.";
        pump();
        if (dialog.IsShown()) // [ModalDialogWatcher.md#left-open]
          dialog.EndModal(wxID_CANCEL);
      });
  activate_menu_item(main_window(), tul(id::File_new_GoogleDriveConnection));
  pump();
  const auto account = saved();
  ASSERT_TRUE(account.has_value()) << "Die Verbindung wurde nicht gespeichert.";
  EXPECT_TRUE(account->google_drive());
  EXPECT_FALSE(account->webdav());
  EXPECT_EQ(account->password(),
            std::string(tu::GoogleDriveTestServer::REFRESH_TOKEN));
  EXPECT_EQ(account->url(), server_->url());

  http::Request put(server_->url() + "/__test/files/fotos/urlaub.jpg", "PUT");
  put.body("jpeg");
  put.expect_success(put.perform());
  ModalDialogWatcher::instance().expect(
      txt::select_ssh_dir(), [](wxDialog &dialog) {
        auto *list = static_cast<wxListCtrl *>(find(dialog, ID_SSH_DIR_LIST));
        EXPECT_TRUE(wait_until([list] {
          return list->FindItem(-1, "[fotos]") != wxNOT_FOUND;
        })) << "Der Ordner im Drive erscheint nicht.";
        dialog.EndModal(wxID_CANCEL);
      });
  SshDirDialog dir_dialog(&main_window(), txt::select_ssh_dir(), *account, "/");
  dir_dialog.ShowModal();
}

TEST_F(
    OAuthAccountTest,
    AnmeldungBeiMicrosoftSpeichertEineOneDriveVerbindung) // [OAuthAccountTest.md#login]
{
  use_one_drive_test_server();
  if (!server_->running())
    GTEST_SKIP()
        << "Der OneDrive-Testserver ließ sich nicht starten (braucht python3).";
  ModalDialogWatcher::instance().expect(
      txt::add_one_drive_connection(), [](wxDialog &dialog) {
        ASSERT_TRUE(wait_until([&dialog] { return dialog.IsShownOnScreen(); }));
        ASSERT_TRUE(
            replace_text(find(dialog, ID_OAUTH_NAME_BOX), ACCOUNT_NAME));
        ASSERT_TRUE(click_on(find(dialog, ID_OAUTH_LOGIN_BUTTON)));
        EXPECT_TRUE(click_when_enabled(find(dialog, wxID_OK),
                                       LOGIN_TIMEOUT_MILLISECONDS))
            << "Die Anmeldung kam nicht an.";
        pump();
        if (dialog.IsShown()) // [ModalDialogWatcher.md#left-open]
          dialog.EndModal(wxID_CANCEL);
      });
  activate_menu_item(main_window(), tul(id::File_new_OneDriveConnection));
  pump();
  const auto account = saved();
  ASSERT_TRUE(account.has_value()) << "Die Verbindung wurde nicht gespeichert.";
  EXPECT_TRUE(account->one_drive());
  EXPECT_FALSE(account->google_drive());
  EXPECT_FALSE(account->password().empty());
  EXPECT_EQ(account->url(), server_->url());

  http::Request put(server_->url() + "/__test/files/fotos/urlaub.jpg", "PUT");
  put.body("jpeg");
  put.expect_success(put.perform());
  ModalDialogWatcher::instance().expect(
      txt::select_ssh_dir(), [](wxDialog &dialog) {
        auto *list = static_cast<wxListCtrl *>(find(dialog, ID_SSH_DIR_LIST));
        EXPECT_TRUE(wait_until([list] {
          return list->FindItem(-1, "[fotos]") != wxNOT_FOUND;
        })) << "Der Ordner im OneDrive erscheint nicht.";
        dialog.EndModal(wxID_CANCEL);
      });
  SshDirDialog dir_dialog(&main_window(), txt::select_ssh_dir(), *account, "/");
  dir_dialog.ShowModal();
}

TEST_F(
    OAuthAccountTest,
    AnmeldungBeiDropboxSpeichertEineDropboxVerbindung) // [OAuthAccountTest.md#login]
{
  use_dropbox_test_server();
  if (!server_->running())
    GTEST_SKIP()
        << "Der Dropbox-Testserver ließ sich nicht starten (braucht python3).";
  ModalDialogWatcher::instance().expect(
      txt::add_dropbox_connection(), [](wxDialog &dialog) {
        ASSERT_TRUE(wait_until([&dialog] { return dialog.IsShownOnScreen(); }));
        ASSERT_TRUE(
            replace_text(find(dialog, ID_OAUTH_NAME_BOX), ACCOUNT_NAME));
        ASSERT_TRUE(click_on(find(dialog, ID_OAUTH_LOGIN_BUTTON)));
        EXPECT_TRUE(click_when_enabled(find(dialog, wxID_OK),
                                       LOGIN_TIMEOUT_MILLISECONDS))
            << "Die Anmeldung kam nicht an.";
        pump();
        if (dialog.IsShown()) // [ModalDialogWatcher.md#left-open]
          dialog.EndModal(wxID_CANCEL);
      });
  activate_menu_item(main_window(), tul(id::File_new_DropboxConnection));
  pump();
  const auto account = saved();
  ASSERT_TRUE(account.has_value()) << "Die Verbindung wurde nicht gespeichert.";
  EXPECT_TRUE(account->dropbox());
  EXPECT_FALSE(account->one_drive());
  EXPECT_EQ(account->password(),
            std::string(tu::DropboxTestServer::REFRESH_TOKEN));

  http::Request put(server_->url() + "/__test/files/Fotos/urlaub.jpg", "PUT");
  put.body("jpeg");
  put.expect_success(put.perform());
  ModalDialogWatcher::instance().expect(
      txt::select_ssh_dir(), [](wxDialog &dialog) {
        auto *list = static_cast<wxListCtrl *>(find(dialog, ID_SSH_DIR_LIST));
        EXPECT_TRUE(wait_until([list] {
          return list->FindItem(-1, "[Fotos]") != wxNOT_FOUND;
        })) << "Der Ordner in der Dropbox erscheint nicht.";
        dialog.EndModal(wxID_CANCEL);
      });
  SshDirDialog dir_dialog(&main_window(), txt::select_ssh_dir(), *account, "/");
  dir_dialog.ShowModal();
}

TEST_F(OAuthAccountTest, OhneKennungSagtDasProgrammDassOneDriveFehlt)
{
  microsoft_auth::settings().client_id.clear();
  ModalDialogWatcher::instance().answer(translation::translate("info"),
                                        wxID_OK);
  activate_menu_item(main_window(), tul(id::File_new_OneDriveConnection));
  pump();
  const auto &messages = ModalDialogWatcher::instance().answered_messages();
  ASSERT_EQ(messages.size(), 1u);
  EXPECT_EQ(messages.front(),
            wxString(translation::translate("one_drive_not_configured")));
}

} // namespace guitest

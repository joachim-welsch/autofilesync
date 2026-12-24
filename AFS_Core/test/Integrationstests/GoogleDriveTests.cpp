/*
 * Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of AFS_Core, the synchronisation engine of AutoFileSync.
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
#include "AfsCommon.h"
#include <functional>
#include "ScopedDeleteMode.h"
#include "SyncRunner.h"
#include "TestPaths.h"
#include "WebDavTestServer.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
import afs_core.cloud_store;
import afs_core.google_drive;
import afs_core.config;
import afs_core.copy_log;
import afs_core.google_auth;
import afs_core.http_client;
import afs_core.sync_file_ssh;
import afs_core.sync_item;
import afs_core.sync_state;
import afs_core.synchronize;
import utilities.percent_encoding;
import utilities.str_util;
import utilities.file_time;

using namespace AFS_Core;
namespace fs = std::filesystem;

namespace {

const std::string ACCOUNT_NAME = "drivetest";

struct ServerFile {
  std::string content;
  std::string modified;
  bool trashed = false;
  bool folder = false;
};

bool wait_for(google_auth::Login &login)
{
  for (int attempt = 0; attempt < 50; ++attempt)
    if (login.finished(std::chrono::milliseconds(100)))
      return true;
  return false;
}

class GoogleDriveTest
    : public ::testing::Test { // [GoogleDriveTests.md#GoogleDriveTest]
protected:
  fs::path local_;
  std::unique_ptr<tu::GoogleDriveTestServer> server_;
  google_auth::Settings real_settings_ = google_auth::settings();
  SshAccount account_;

  virtual int page_size() const { return 0; }

  void SetUp() override
  {
    const std::string test_name =
        testing::UnitTest::GetInstance()->current_test_info()->name();
    local_ = fs::temp_directory_path() /
             ("autofilesync_drivetest_" + test_name + "_" +
              std::to_string(TestPaths::process_id()));
    fs::remove_all(local_);
    fs::create_directories(local_);
    server_ = std::make_unique<tu::GoogleDriveTestServer>(page_size());
    if (!server_->running())
      GTEST_SKIP() << "The Google Drive test server could not be started "
                      "(needs python3).";
    google_auth::settings() = {tu::GoogleDriveTestServer::CLIENT_ID,
                               tu::GoogleDriveTestServer::CLIENT_SECRET,
                               server_->url() + "/auth",
                               server_->url() + "/token", server_->url()};
    account_.set_name(ACCOUNT_NAME + "-" +
                      test_name); // [GoogleDriveTests.md#account-per-test]
    account_.set_google_drive(true);
    account_.set_url(server_->url());
    account_.set_password(tu::GoogleDriveTestServer::REFRESH_TOKEN);
    Config::instance().add(account_);
    Synchronize::start();
  }

  void TearDown() override
  {
    Config::instance().reset();
    google_auth::settings() = real_settings_;
    server_.reset();
    fs::remove_all(local_);
  }

  static void write(const fs::path &file, const std::string &content)
  {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << content;
  }

  static std::string content_of(const fs::path &file)
  {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
  }

  void put_on_server(const std::string &path, const std::string &content) const
  {
    http::Request request(server_->url() + "/__test/files/" + path, "PUT");
    request.body(content);
    request.expect_success(request.perform());
  }

  std::map<std::string, ServerFile>
  on_server() const // [GoogleDriveTests.md#on_server]
  {
    http::Request request(server_->url() + "/__test/files", "GET");
    request.expect_success(request.perform());
    boost::property_tree::ptree files;
    std::istringstream json(request.response());
    boost::property_tree::read_json(json, files);
    std::map<std::string, ServerFile> found;
    for (const auto &[key, file] : files)
      if (!file.get<bool>("trashed"))
        found[file.get<std::string>("path")] = {
            file.get<std::string>("content"),
            file.get<std::string>("modifiedTime"), false,
            file.get<bool>("folder")};
    return found;
  }

  std::wstring remote_path(const std::string &path = "") const
  {
    return util::string_to_wstring(account_.name() + ":/" + path);
  }

  SyncItem upload_item() const
  {
    return SyncItem(L"Hoch", SyncItemType::Tree, local_.wstring(),
                    remote_path("sicherung"), L"*");
  }
};

class PagedGoogleDriveTest
    : public GoogleDriveTest { // [GoogleDriveTests.md#PagedGoogleDriveTest]
protected:
  int page_size() const override { return 2; }
};

TEST_F(GoogleDriveTest,
       LoginThroughTheBrowserYieldsARefreshToken) // [GoogleDriveTests.md#login]
{
  google_auth::Login login;
  std::thread browser(tu::visit_like_a_browser, login.browser_url());
  const bool finished = wait_for(login);
  browser.join();
  ASSERT_TRUE(finished) << "The redirect of the login never arrived.";
  EXPECT_EQ(login.refresh_token(), tu::GoogleDriveTestServer::REFRESH_TOKEN);
}

TEST_F(GoogleDriveTest, LoginRefusedByTheUserFails)
{
  google_auth::Login login;
  const std::string url = login.browser_url();
  const std::string redirect = percent::decoded(url.substr(
      url.find("redirect_uri=") + 13, url.find('&', url.find("redirect_uri=")) -
                                          url.find("redirect_uri=") - 13));
  std::thread browser(tu::visit_like_a_browser,
                      redirect + "/?error=access_denied&state=fremd");
  const bool finished = wait_for(login);
  browser.join();
  ASSERT_TRUE(finished);
  EXPECT_THROW(login.refresh_token(), http::Error);
}

TEST_F(GoogleDriveTest, RevokedLoginIsAnErrorNotAnAbsence)
{
  put_on_server("brief.txt", "hallo");
  account_.set_password("widerrufen");
  EXPECT_THROW(google_drive::stat(account_, "/brief.txt"), http::Error);
}

TEST_F(
    GoogleDriveTest,
    ATokenAddressThatIsPlainOrAnswersNoJsonIsAnError) // [GoogleDriveTests.md#token-address]
{
  put_on_server("brief.txt", "hallo");
  const std::string token_url = google_auth::settings().token_url;

  google_auth::settings().token_url = "http://token.example.org/token";
  EXPECT_THROW(google_drive::stat(account_, "/brief.txt"), http::Error);
  google_auth::settings().token_url = server_->url() + "/gibt-es-nicht";
  EXPECT_THROW(google_drive::stat(account_, "/brief.txt"), http::Error);

  google_auth::settings().token_url = token_url;
  EXPECT_TRUE(google_drive::stat(account_, "/brief.txt").has_value())
      << "a failed sign-in must not be remembered";
}

TEST_F(GoogleDriveTest,
       RefusedRequestTellsTheReasonOfTheServer) // [GoogleDriveTests.md#reason]
{
  http::Request request(server_->url() + "/drive/v3/files", "GET");
  request.bearer("falsch");
  const auto status = request.perform();
  try {
    request.expect_success(status);
    FAIL() << "A request without a valid token was accepted.";
  } catch (const http::Error &e) {
    EXPECT_NE(std::string(e.what()).find("HTTP 401: Invalid Credentials "),
              std::string::npos)
        << e.what();
    EXPECT_EQ(e.reason, fsu::FileInfoResult::AuthenticationFailed);
  }
}

TEST(
    HttpReasonTests,
    StatusAndAnswerGiveTheReason) // [GoogleDriveTests.md#StatusAndAnswerGiveTheReason]
{
  using fsu::FileInfoResult;
  EXPECT_EQ(http::reason_of(401, ""), FileInfoResult::AuthenticationFailed);
  EXPECT_EQ(http::reason_of(403, ""), FileInfoResult::PermissionDenied);
  EXPECT_EQ(http::reason_of(404, ""), FileInfoResult::FileNotExist);
  EXPECT_EQ(http::reason_of(405, ""), FileInfoResult::UnsupportedOperation);
  EXPECT_EQ(http::reason_of(501, ""), FileInfoResult::UnsupportedOperation);
  for (const long later : {429L, 502L, 503L, 504L})
    EXPECT_EQ(http::reason_of(later, ""), FileInfoResult::ServerUnavailable)
        << later;
  EXPECT_EQ(http::reason_of(507, ""), FileInfoResult::RemoteStorageFull);
  EXPECT_EQ(
      http::reason_of(
          403, R"({"error":{"errors":[{"reason":"storageQuotaExceeded"}]}})"),
      FileInfoResult::RemoteStorageFull)
      << "Google Drive";
  EXPECT_EQ(
      http::reason_of(409, R"({"error_summary":"path/insufficient_space/.."})"),
      FileInfoResult::RemoteStorageFull)
      << "Dropbox";
  EXPECT_EQ(http::reason_of(507, R"({"error":{"code":"quotaLimitReached"}})"),
            FileInfoResult::RemoteStorageFull)
      << "OneDrive";
  EXPECT_EQ(
      http::reason_of(409, R"({"error_summary":"path/conflict/file/.."})"),
      FileInfoResult::UnknownError)
      << "ein Konflikt ist kein voller Speicher";
  EXPECT_EQ(http::reason_of(500, ""), FileInfoResult::UnknownError);
  EXPECT_EQ(http::reason_of(413, ""), FileInfoResult::FileTooLarge)
      << "zu gross fuer den Server, nicht fuer den freien Platz";
  EXPECT_EQ(
      http::reason_of(
          413, R"({"error":{"errors":[{"reason":"storageQuotaExceeded"}]}})"),
      FileInfoResult::RemoteStorageFull)
      << "sagt der Server \"voll\", dann ist er voll";
  EXPECT_EQ(http::reason_of(414, ""), FileInfoResult::PathTooLong);
}

TEST(
    HttpReasonTests,
    ACertificateThatIsNotAcceptedIsAServerThatIsNotTrusted) // [GoogleDriveTests.md#ACertificateThatIsNotAcceptedIsAServerThatIsNotTrusted]
{
  using fsu::FileInfoResult;
  EXPECT_EQ(http::transport_reason(60), FileInfoResult::ServerNotTrusted)
      << "CURLE_PEER_FAILED_VERIFICATION";
  EXPECT_EQ(http::transport_reason(83), FileInfoResult::ServerNotTrusted)
      << "CURLE_SSL_ISSUER_ERROR";
  EXPECT_EQ(http::transport_reason(90), FileInfoResult::ServerNotTrusted)
      << "CURLE_SSL_PINNEDPUBKEYNOTMATCH";
  EXPECT_EQ(http::transport_reason(91), FileInfoResult::ServerNotTrusted)
      << "CURLE_SSL_INVALIDCERTSTATUS";
  EXPECT_EQ(http::transport_reason(35), FileInfoResult::ServerUnreachable)
      << "CURLE_SSL_CONNECT_ERROR: kein Handshake ist kein Urteil ueber das "
         "Zertifikat";
  EXPECT_EQ(http::transport_reason(6), FileInfoResult::NetworkUnavailable)
      << "CURLE_COULDNT_RESOLVE_HOST";
  EXPECT_EQ(http::transport_reason(28), FileInfoResult::ConnectionTimeout)
      << "CURLE_OPERATION_TIMEDOUT";
  EXPECT_EQ(http::transport_reason(56), FileInfoResult::ConnectionLost)
      << "CURLE_RECV_ERROR";
}

TEST_F(
    GoogleDriveTest,
    AStaleAccessTokenIsRenewedOnceAndTheRequestRepeated) // [GoogleDriveTests.md#AStaleAccessTokenIsRenewedOnceAndTheRequestRepeated]
{
  put_on_server("ordner/brief.txt", "hallo");
  oauth::set_access_token_for_test(account_, "veraltet");

  EXPECT_TRUE(ssh_exists(remote_path("ordner/brief.txt")))
      << "nach HTTP 401 wird das Token erneuert und die Anfrage wiederholt";
  EXPECT_NE(oauth::access_token(account_), "veraltet");
}

TEST_F(
    GoogleDriveTest,
    ARefusedRenewalIsAnExpiredSignInAndEndsTheItem) // [GoogleDriveTests.md#ARefusedRenewalIsAnExpiredSignInAndEndsTheItem]
{
  SshAccount revoked = account_;
  revoked.set_name(account_.name() + "-widerrufen");
  revoked.set_password("widerrufen");
  Config::instance().add(revoked);
  const std::wstring folder =
      util::string_to_wstring(revoked.name()) + L":/ordner";
  SyncReport report;
  {
    SyncReportGuard guard(&report);
    EXPECT_TRUE(ssh_list_dir(folder).empty());
    EXPECT_TRUE(sync_abandoned());
  }

  EXPECT_EQ(ssh_remove_refusal(folder + L"/brief.txt"),
            fsu::FileInfoResult::AccessTokenExpired);
  ASSERT_EQ(report.errors().size(), 1u);
  EXPECT_NE(report.errors().front().find(fsu::make_error_message(
                fsu::FileInfoResult::AccessTokenExpired)),
            std::wstring::npos)
      << report.errors().front();
}

TEST_F(GoogleDriveTest, StatTellsFileFolderAndAbsenceApart)
{
  put_on_server("ordner/brief.txt", "hallo");
  const auto file = google_drive::stat(account_, "/ordner/brief.txt");
  const auto folder = google_drive::stat(account_, "/ordner");
  ASSERT_TRUE(file.has_value());
  ASSERT_TRUE(folder.has_value());
  EXPECT_FALSE(file->is_directory);
  EXPECT_EQ(file->size, 5u);
  EXPECT_TRUE(folder->is_directory);
  EXPECT_FALSE(google_drive::stat(account_, "/ordner/fehlt.txt").has_value());
  EXPECT_FALSE(google_drive::stat(account_, "/fehlt/brief.txt").has_value());
  EXPECT_TRUE(google_drive::stat(account_, "/")->is_directory);
}

TEST_F(PagedGoogleDriveTest, ListFollowsEveryPage)
{
  for (const char *name : {"a.txt", "b.txt", "c.txt", "d.txt", "e.txt"})
    put_on_server(std::string("viele/") + name, "x");
  EXPECT_EQ(google_drive::list(account_, "/viele").size(), 5u);
}

TEST_F(
    GoogleDriveTest,
    NamesWithQuotesAndUmlautsSurvive) // [GoogleDriveTests.md#difficult-names]
{
  const std::string name = "Anna's \"Gr\xC3\xB6\xC3\x9F"
                           "e\" \\ 100%.txt";
  write(local_ / "quelle.txt", "inhalt");
  google_drive::make_directory(account_, "/ordner");
  ASSERT_EQ(
      google_drive::upload(local_ / "quelle.txt", account_, "/ordner/" + name),
      CopyResult::OK);
  const auto entry = google_drive::stat(account_, "/ordner/" + name);
  ASSERT_TRUE(entry.has_value());
  EXPECT_EQ(entry->name, name);
  EXPECT_EQ(on_server().at("ordner/" + name).content, "inhalt");
}

TEST_F(GoogleDriveTest, UploadCreatesThenReplacesAndKeepsTheTime)
{
  write(local_ / "bericht.txt", "erste fassung");
  fs::last_write_time(local_ / "bericht.txt", fs::file_time_type::clock::now() -
                                                  std::chrono::hours(50));
  ASSERT_EQ(
      google_drive::upload(local_ / "bericht.txt", account_, "/bericht.txt"),
      CopyResult::OK);
  EXPECT_EQ(google_drive::stat(account_, "/bericht.txt")->mtime,
            file_time::to_time_t(fs::last_write_time(local_ / "bericht.txt")));
  write(local_ / "bericht.txt", "zweite");
  ASSERT_EQ(
      google_drive::upload(local_ / "bericht.txt", account_, "/bericht.txt"),
      CopyResult::OK);
  const auto files = on_server();
  EXPECT_EQ(files.size(), 1u)
      << "The second upload made a second file of the same name.";
  EXPECT_EQ(files.at("bericht.txt").content, "zweite");
}

TEST_F(GoogleDriveTest, DownloadKeepsContentAndTime)
{
  write(local_ / "bild.bin", std::string(200000, 'x') + "ende");
  fs::last_write_time(local_ / "bild.bin", fs::file_time_type::clock::now() -
                                               std::chrono::hours(30));
  ASSERT_EQ(google_drive::upload(local_ / "bild.bin", account_, "/bild.bin"),
            CopyResult::OK);
  ASSERT_EQ(
      google_drive::download(account_, "/bild.bin", local_ / "zurueck.bin"),
      CopyResult::OK);
  EXPECT_EQ(content_of(local_ / "zurueck.bin"),
            content_of(local_ / "bild.bin"));
  EXPECT_EQ(file_time::to_time_t(fs::last_write_time(local_ / "zurueck.bin")),
            file_time::to_time_t(fs::last_write_time(local_ / "bild.bin")));
}

TEST_F(GoogleDriveTest,
       RemovePutsTheFileIntoTheTrashOfTheDrive) // [GoogleDriveTests.md#trash]
{
  put_on_server("weg.txt", "x");
  google_drive::remove(account_, "/weg.txt");
  EXPECT_FALSE(google_drive::stat(account_, "/weg.txt").has_value());
  EXPECT_TRUE(on_server().empty());
  EXPECT_THROW(google_drive::remove(account_, "/weg.txt"), http::Error);
}

TEST_F(
    GoogleDriveTest,
    AnAnswerThatMakesNoSenseIsAnErrorAndNothingIsSentAfterIt) // [GoogleDriveTests.md#nonsense]
{
  put_on_server("brief.txt", "hallo");
  write(local_ / "neu.txt", "neu");
  SshAccount plain = account_;
  plain.set_url("http://drive.example.org");
  const auto tell = [&](const std::string &answer,
                        const std::string &request_of = "") {
    http::Request request(server_->url() + "/__test/answer" + request_of,
                          "PUT");
    request.body(answer);
    request.expect_success(request.perform());
  };

  EXPECT_THROW(google_drive::stat(plain, "/brief.txt"), http::Error);
  tell("das ist kein JSON");
  EXPECT_THROW(google_drive::stat(account_, "/brief.txt"), http::Error);
  tell("", "?method=POST");
  EXPECT_THROW(std::ignore = google_drive::upload(local_ / "neu.txt", account_,
                                                  "/neu.txt"),
               http::Error)
      << "an upload without a place to send it to";

  EXPECT_EQ(on_server().count("neu.txt"), 0u);
  EXPECT_TRUE(google_drive::stat(account_, "/brief.txt").has_value())
      << "the next answer is taken as it comes";
}

TEST_F(
    GoogleDriveTest,
    AFolderOrFileThatIsNotThereIsNamedNotGuessed) // [GoogleDriveTests.md#missing]
{
  put_on_server("a/alt.txt", "alt");

  EXPECT_THROW(google_drive::list(account_, "/fehlt"), http::Error);
  EXPECT_THROW(google_drive::move(account_, "/a/fehlt.txt", "/a/neu.txt"),
               http::Error);

  EXPECT_EQ(on_server().count("a/neu.txt"), 0u);
  EXPECT_EQ(on_server().at("a/alt.txt").content, "alt");
}

TEST_F(
    GoogleDriveTest,
    ATokenAnswerThatIsNoJsonIsAnErrorAndNotRemembered) // [GoogleDriveTests.md#token-address]
{
  put_on_server("brief.txt", "hallo");
  const auto tell = [&](const std::string &answer,
                        const std::string &request_of = "") {
    http::Request request(server_->url() + "/__test/answer" + request_of,
                          "PUT");
    request.body(answer);
    request.expect_success(request.perform());
  };

  tell("<html>Anmeldung im WLAN</html>", "?token=1");
  EXPECT_THROW(google_drive::stat(account_, "/brief.txt"), http::Error);

  EXPECT_TRUE(google_drive::stat(account_, "/brief.txt").has_value());
}

TEST_F(
    GoogleDriveTest,
    AStopEndsAnUploadAndADownloadAndIsNoError) // [GoogleDriveTests.md#stopped]
{
  put_on_server("fern.bin", std::string(200 * 1024, 'f'));
  write(local_ / "hier.bin", std::string(200 * 1024, 'h'));
  Config::instance().settings().transfer_limit_kb(10);
  const auto stopped = [](const std::function<CopyResult()> &transfer) {
    std::thread stopper([] {
      std::this_thread::sleep_for(std::chrono::milliseconds(400));
      Synchronize::stop();
    });
    const CopyResult result = transfer();
    stopper.join();
    Synchronize::start();
    return result;
  };

  EXPECT_EQ(stopped([&] {
              return google_drive::upload(local_ / "hier.bin", account_,
                                          "/hoch.bin");
            }),
            CopyResult::Stopped);
  EXPECT_EQ(stopped([&] {
              return google_drive::download(account_, "/fern.bin",
                                            local_ / "da.bin");
            }),
            CopyResult::Stopped);

  EXPECT_EQ(on_server().count("hoch.bin"), 0u)
      << "half a file must not pass for the file";
}

TEST_F(GoogleDriveTest, MoveRenamesMovesAndNeverReplaces)
{
  put_on_server("a/alt.txt", "alt");
  put_on_server("b/besetzt.txt", "besetzt");
  google_drive::move(account_, "/a/alt.txt", "/a/neu.txt");
  google_drive::move(account_, "/a/neu.txt", "/b/neu.txt");
  EXPECT_EQ(on_server().at("b/neu.txt").content, "alt");
  EXPECT_THROW(google_drive::move(account_, "/b/neu.txt", "/b/besetzt.txt"),
               http::Error);
  EXPECT_EQ(on_server().at("b/besetzt.txt").content, "besetzt");
}

TEST_F(
    GoogleDriveTest,
    AFolderNameWithQuotesAndAControlCharacterArrivesAsItIs) // [GoogleDriveTests.md#difficult-names]
{
  const std::string name = "Der \"neue\" Ordner\x07";

  google_drive::make_directory(account_, "/" + name);

  const auto files = on_server();
  ASSERT_EQ(files.size(), 1u);
  EXPECT_EQ(files.begin()->first, name);
  EXPECT_TRUE(files.begin()->second.folder);
}

TEST_F(GoogleDriveTest, MakeDirectoryAcceptsAnExistingFolderButNotAFile)
{
  google_drive::make_directory(account_, "/neu");
  EXPECT_NO_THROW(google_drive::make_directory(account_, "/neu"));
  EXPECT_EQ(on_server().size(), 1u);
  put_on_server("datei", "x");
  EXPECT_THROW(google_drive::make_directory(account_, "/datei"), http::Error);
}

TEST_F(GoogleDriveTest, RemoteFunctionsReachTheDriveThroughTheAccountName)
{
  put_on_server("ordner/brief.txt", "hallo");
  EXPECT_TRUE(ssh_exists(remote_path("ordner/brief.txt")));
  EXPECT_TRUE(ssh_is_directory(remote_path("ordner")));
  EXPECT_TRUE(ssh_mkdir_p(remote_path("a/b/c")));
  EXPECT_TRUE(ssh_rename(remote_path("ordner/brief.txt"),
                         remote_path("ordner/post.txt")));
  EXPECT_EQ(ssh_list_dir(remote_path("ordner")).size(), 1u);
  EXPECT_TRUE(ssh_remove_file(remote_path("ordner/post.txt")));
  EXPECT_FALSE(ssh_exists(remote_path("ordner/post.txt")));
}

TEST_F(GoogleDriveTest, TreeIsUploadedOnceAndThenLeftAlone)
{
  write(local_ / "oben.txt", "1");
  write(local_ / "tief" / "tiefer" / "unten.txt", "22");
  EXPECT_EQ(tu::run_sync(upload_item()), 2u);
  const auto files = on_server();
  EXPECT_EQ(files.at("sicherung/oben.txt").content, "1");
  EXPECT_EQ(files.at("sicherung/tief/tiefer/unten.txt").content, "22");
  EXPECT_EQ(tu::run_sync(upload_item()), 0u)
      << "An unchanged tree was uploaded again.";
}

TEST_F(GoogleDriveTest, TreeIsDownloaded)
{
  put_on_server("sicherung/oben.txt", "1");
  put_on_server("sicherung/tief/unten.txt", "22");
  const SyncItem item(L"Herunter", SyncItemType::Tree, remote_path("sicherung"),
                      local_.wstring(), L"*");
  EXPECT_EQ(tu::run_sync(item), 2u);
  EXPECT_EQ(content_of(local_ / "oben.txt"), "1");
  EXPECT_EQ(content_of(local_ / "tief" / "unten.txt"), "22");
  EXPECT_EQ(tu::run_sync(item), 0u)
      << "An unchanged tree was downloaded again.";
}

TEST_F(GoogleDriveTest, ChangedFileDeletionAndEarlierVersionReachTheDrive)
{
  write(local_ / "bericht.txt", "alt");
  write(local_ / "geht.txt", "2");
  fs::last_write_time(local_ / "bericht.txt", fs::file_time_type::clock::now() -
                                                  std::chrono::hours(10));
  SyncItem item = upload_item();
  item.delete_in_target(true);
  item.father_son_principle(true);
  ASSERT_EQ(tu::run_sync(item), 2u);
  write(local_ / "bericht.txt", "neuer");
  fs::remove(local_ / "geht.txt");
  tu::run_sync(item);
  const auto files = on_server();
  EXPECT_EQ(files.at("sicherung/bericht.txt").content, "neuer");
  EXPECT_EQ(files.at("sicherung/bericht.txt.bak.1").content, "alt");
  EXPECT_EQ(files.count("sicherung/geht.txt"), 0u);
}

TEST_F(GoogleDriveTest, TwoWaySyncCarriesChangesAndDeletionsBothWays)
{
  write(local_ / "lokal.txt", "von hier");
  put_on_server("sicherung/fern.txt", "von dort");
  SyncItem item = upload_item();
  item.two_way_sync(true);
  SyncState state(item.source(), item.target());
  tu::run_sync(item, state);
  EXPECT_EQ(on_server().at("sicherung/lokal.txt").content, "von hier");
  EXPECT_EQ(content_of(local_ / "fern.txt"), "von dort");
  EXPECT_EQ(tu::run_sync(item, state), 0u)
      << "A settled two-way pair was copied again.";

  const tu::ScopedDeleteMode permanent(DeleteMode::Permanent);
  fs::remove(local_ / "fern.txt");
  google_drive::remove(account_, "/sicherung/lokal.txt");
  tu::run_sync(item, state);
  EXPECT_EQ(on_server().count("sicherung/fern.txt"), 0u)
      << "The local deletion did not reach the drive.";
  EXPECT_FALSE(fs::exists(local_ / "lokal.txt"))
      << "The deletion in the drive did not come back.";
}

TEST_F(
    GoogleDriveTest,
    ALocalFileThatCannotBeOpenedAndAMissingOneOnTheDriveAreErrors) // [GoogleDriveTests.md#local-file]
{
  put_on_server("da.txt", "vom server");

  EXPECT_THROW(std::ignore = google_drive::download(
                   account_, "/da.txt", local_ / "kein" / "ordner.txt"),
               http::Error);
  EXPECT_THROW(std::ignore = google_drive::upload(local_ / "fehlt.txt",
                                                  account_, "/da.txt"),
               http::Error);
  EXPECT_THROW(std::ignore = google_drive::download(account_, "/fehlt.txt",
                                                    local_ / "nie.txt"),
               http::Error);

  EXPECT_FALSE(fs::exists(local_ / "kein"));
  EXPECT_FALSE(fs::exists(local_ / "nie.txt"));
  EXPECT_EQ(on_server().at("da.txt").content, "vom server");
}

TEST_F(
    GoogleDriveTest,
    APartOfAFileIsReadThroughTheKindOfTheAccount) // [GoogleDriveTests.md#ranges]
{
  put_on_server("film.bin", "0123456789");
  std::ofstream(local_ / "teil.bin", std::ios::binary) << std::string(10, '.');
  std::fstream out(local_ / "teil.bin",
                   std::ios::in | std::ios::out | std::ios::binary);

  EXPECT_TRUE(cloud_store::reads_ranges(account_));
  EXPECT_TRUE(cloud_store::download_range(account_, "/film.bin", out, 6, 3,
                                          [](std::uint64_t) {}));

  out.close();
  EXPECT_EQ(content_of(local_ / "teil.bin"), "......678.");
}

TEST_F(GoogleDriveTest,
       APartOfAFileIsRead) // [GoogleDriveTests.md#ranges]
{
  put_on_server("film.bin", "0123456789");
  std::ofstream(local_ / "teil.bin", std::ios::binary) << std::string(10, '.');
  std::fstream out(local_ / "teil.bin",
                   std::ios::in | std::ios::out | std::ios::binary);
  std::uint64_t reported = 0;

  EXPECT_TRUE(google_drive::download_range(
      account_, "/film.bin", out, 3, 4,
      [&reported](std::uint64_t added) { reported += added; }));

  out.close();
  EXPECT_EQ(content_of(local_ / "teil.bin"), "...3456...");
  EXPECT_EQ(reported, 4u);
}

} // namespace

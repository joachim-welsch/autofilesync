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
#include <algorithm>
#include "ScopedDeleteMode.h"
#include "SyncRunner.h"
#include "TestPaths.h"
#include "WebDavTestServer.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
import afs_core.web_dav;
import afs_core.http_client;
import afs_core.config;
import afs_core.ssh_dir_inspector;
import afs_core.ssh_unreachable;
import afs_core.sync_file_ssh;
import afs_core.sync_item;
import afs_core.sync_state;
import afs_core.synchronize;
import utilities.str_util;
import utilities.file_time;

using namespace AFS_Core;
namespace fs = std::filesystem;

namespace {

const std::string ACCOUNT_NAME = "davtest";

class WebDavTest : public ::testing::Test { // [WebDavTests.md#WebDavTest]
protected:
  fs::path root_;
  fs::path remote_;
  fs::path local_;
  std::unique_ptr<tu::WebDavTestServer> server_;
  SshAccount account_;

  virtual bool server_keeps_time() const { return true; }
  virtual bool server_reads_ranges() const { return true; }

  void SetUp() override
  {
    const std::string test_name =
        testing::UnitTest::GetInstance()->current_test_info()->name();
    root_ = fs::temp_directory_path() /
            ("autofilesync_webdavtest_" + test_name + "_" +
             std::to_string(TestPaths::process_id()));
    fs::remove_all(root_);
    remote_ = root_ / "server";
    local_ = root_ / "lokal";
    fs::create_directories(remote_);
    fs::create_directories(local_);
    server_ = std::make_unique<tu::WebDavTestServer>(
        remote_, server_keeps_time(), false, server_reads_ranges());
    if (!server_->running())
      GTEST_SKIP()
          << "The WebDAV test server could not be started (needs python3).";
    account_.set_name(ACCOUNT_NAME);
    account_.set_url(server_->url());
    account_.set_user(tu::WebDavTestServer::USER);
    account_.set_password(tu::WebDavTestServer::PASSWORD);
    Config::instance().add(account_);
    Synchronize::start();
  }

  void TearDown() override
  {
    Config::instance().reset();
    server_.reset();
    fs::remove_all(root_);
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

  static void set_age(const fs::path &file, std::chrono::hours age)
  {
    fs::last_write_time(file, fs::file_time_type::clock::now() - age);
  }

  std::wstring remote_path(const std::string &path = "") const
  {
    return util::string_to_wstring(ACCOUNT_NAME + ":/" + path);
  }

  SyncItem upload_item(SyncItemType type = SyncItemType::Tree) const
  {
    return SyncItem(L"Hoch", type, local_.wstring(), remote_path(), L"*");
  }

  SyncItem download_item(SyncItemType type = SyncItemType::Tree) const
  {
    return SyncItem(L"Herunter", type, remote_path(), local_.wstring(), L"*");
  }
};

class PlainWebDavTest : public WebDavTest { // [WebDavTests.md#PlainWebDavTest]
protected:
  bool server_keeps_time() const override { return false; }
};

TEST_F(WebDavTest, StatTellsFileDirectoryAndAbsenceApart)
{
  write(remote_ / "brief.txt", "hallo");
  fs::create_directories(remote_ / "ordner");
  const auto file = webdav::stat(account_, "/brief.txt");
  const auto directory = webdav::stat(account_, "/ordner");
  ASSERT_TRUE(file.has_value());
  ASSERT_TRUE(directory.has_value());
  EXPECT_FALSE(file->is_directory);
  EXPECT_EQ(file->size, 5u);
  EXPECT_EQ(file->mtime,
            file_time::to_time_t(fs::last_write_time(remote_ / "brief.txt")));
  EXPECT_TRUE(directory->is_directory);
  EXPECT_FALSE(webdav::stat(account_, "/fehlt.txt").has_value());
}

TEST_F(
    WebDavTest,
    ListNamesTheEntriesButNotTheDirectoryItself) // [WebDavTests.md#difficult-names]
{
  write(remote_ / "ordner" / "mit leer zeichen.txt", "a");
  write(remote_ / "ordner" /
            util::string_to_wstring("Gr\xC3\xB6\xC3\x9F"
                                    "e 100%.txt"),
        "bb"); // a narrow string would be read in the ANSI code page on Windows
  fs::create_directories(remote_ / "ordner" / "unter");
  std::vector<webdav::Entry> entries = webdav::list(account_, "/ordner");
  std::ranges::sort(entries, {}, &webdav::Entry::name);
  ASSERT_EQ(entries.size(), 3u);
  EXPECT_EQ(entries[0].name, "Gr\xC3\xB6\xC3\x9F"
                             "e 100%.txt");
  EXPECT_EQ(entries[0].size, 2u);
  EXPECT_EQ(entries[1].name, "mit leer zeichen.txt");
  EXPECT_EQ(entries[2].name, "unter");
  EXPECT_TRUE(entries[2].is_directory);
  EXPECT_TRUE(webdav::list(account_, "/ordner/unter").empty());
}

TEST_F(WebDavTest, UploadAndDownloadKeepContentAndTime)
{
  write(local_ / "bild.bin", std::string(300000, 'x') + "ende");
  set_age(local_ / "bild.bin", std::chrono::hours(50));
  EXPECT_EQ(webdav::upload(local_ / "bild.bin", account_, "/bild kopie.bin"),
            CopyResult::OK);
  EXPECT_EQ(content_of(remote_ / "bild kopie.bin"),
            content_of(local_ / "bild.bin"));
  EXPECT_EQ(
      file_time::to_time_t(fs::last_write_time(remote_ / "bild kopie.bin")),
      file_time::to_time_t(fs::last_write_time(local_ / "bild.bin")));

  EXPECT_EQ(
      webdav::download(account_, "/bild kopie.bin", local_ / "zurueck.bin"),
      CopyResult::OK);
  EXPECT_EQ(content_of(local_ / "zurueck.bin"),
            content_of(local_ / "bild.bin"));
  EXPECT_EQ(file_time::to_time_t(fs::last_write_time(local_ / "zurueck.bin")),
            file_time::to_time_t(fs::last_write_time(local_ / "bild.bin")));
}

TEST_F(
    WebDavTest,
    ALocalFileThatCannotBeOpenedIsAnErrorAndTheServerKeepsWhatItHas) // [WebDavTests.md#local-file]
{
  write(remote_ / "da.txt", "vom server");

  EXPECT_THROW(std::ignore = webdav::download(account_, "/da.txt",
                                              local_ / "kein" / "ordner.txt"),
               webdav::Error);
  EXPECT_THROW(std::ignore =
                   webdav::upload(local_ / "fehlt.txt", account_, "/da.txt"),
               webdav::Error);

  EXPECT_FALSE(fs::exists(local_ / "kein"));
  EXPECT_EQ(content_of(remote_ / "da.txt"), "vom server");
}

TEST_F(WebDavTest, EmptyFileTravelsBothWays)
{
  write(local_ / "leer.txt", "");
  EXPECT_EQ(webdav::upload(local_ / "leer.txt", account_, "/leer.txt"),
            CopyResult::OK);
  EXPECT_TRUE(fs::is_empty(remote_ / "leer.txt"));
  EXPECT_EQ(webdav::download(account_, "/leer.txt", local_ / "zurueck.txt"),
            CopyResult::OK);
  EXPECT_TRUE(fs::is_empty(local_ / "zurueck.txt"));
}

TEST_F(WebDavTest, MakeDirectoryAcceptsAnExistingDirectoryButNotAFile)
{
  webdav::make_directory(account_, "/neu");
  EXPECT_TRUE(fs::is_directory(remote_ / "neu"));
  EXPECT_NO_THROW(webdav::make_directory(account_, "/neu"));
  write(remote_ / "datei", "x");
  EXPECT_THROW(webdav::make_directory(account_, "/datei"), webdav::Error);
}

TEST_F(WebDavTest, MoveNeverReplacesAnExistingFile)
{
  write(remote_ / "alt.txt", "alt");
  write(remote_ / "besetzt.txt", "besetzt");
  webdav::move(account_, "/alt.txt", "/neu.txt");
  EXPECT_EQ(content_of(remote_ / "neu.txt"), "alt");
  EXPECT_THROW(webdav::move(account_, "/neu.txt", "/besetzt.txt"),
               webdav::Error);
  EXPECT_EQ(content_of(remote_ / "besetzt.txt"), "besetzt");
}

TEST_F(WebDavTest, RemoveDeletesAndReportsAMissingFile)
{
  write(remote_ / "weg.txt", "x");
  webdav::remove(account_, "/weg.txt");
  EXPECT_FALSE(fs::exists(remote_ / "weg.txt"));
  EXPECT_THROW(webdav::remove(account_, "/weg.txt"), webdav::Error);
}

TEST_F(
    WebDavTest,
    WrongPasswordIsAnErrorNotAnAbsence) // [WebDavTests.md#WrongPasswordIsAnErrorNotAnAbsence]
{
  write(remote_ / "brief.txt", "hallo");
  account_.set_password("falsch");
  EXPECT_THROW(webdav::stat(account_, "/brief.txt"), webdav::Error);
  EXPECT_THROW(webdav::list(account_, "/"), webdav::Error);
}

TEST_F(WebDavTest, ServerThatDoesNotAnswerIsUnreachable)
{
  const std::string url = server_->url();
  server_.reset();
  account_.set_url(url);
  EXPECT_THROW(webdav::stat(account_, "/brief.txt"), SshUnreachable);
}

TEST_F(
    WebDavTest,
    UnencryptedAddressOutsideThisComputerIsRefused) // [WebDavTests.md#UnencryptedAddressOutsideThisComputerIsRefused]
{
  account_.set_url("http://cloud.example.org/dav");
  EXPECT_THROW(webdav::stat(account_, "/brief.txt"), webdav::Error);
  account_.set_url("http://localhost.example.org/dav");
  EXPECT_THROW(webdav::stat(account_, "/brief.txt"), webdav::Error);
}

class NextcloudLayoutTest
    : public ::testing::Test { // [WebDavTests.md#NextcloudLayoutTest]
protected:
  fs::path root_ =
      fs::temp_directory_path() /
      ("autofilesync_nextcloudtest_" + std::to_string(TestPaths::process_id()));
  std::unique_ptr<tu::WebDavTestServer> server_;
  SshAccount account_;

  void SetUp() override
  {
    fs::remove_all(root_);
    fs::create_directories(root_ / "bilder");
    server_ = std::make_unique<tu::WebDavTestServer>(root_, true, true);
    if (!server_->running())
      GTEST_SKIP()
          << "The WebDAV test server could not be started (needs python3).";
    account_.set_user(tu::WebDavTestServer::USER);
    account_.set_password(tu::WebDavTestServer::PASSWORD);
  }

  void TearDown() override
  {
    server_.reset();
    fs::remove_all(root_);
  }

  std::string dav_address() const
  {
    return server_->url() + tu::WebDavTestServer::NEXTCLOUD_PREFIX;
  }
};

TEST_F(
    NextcloudLayoutTest,
    ServerAddressAloneLeadsToTheFilesOfTheUser) // [WebDavTests.md#NextcloudLayoutTest]
{
  account_.set_url(server_->url() + "/");
  EXPECT_THROW(webdav::stat(account_, "/"), webdav::Error)
      << "The front page must not pass for a WebDAV folder.";
  EXPECT_EQ(webdav::working_address(account_), dav_address());
  account_.set_url(webdav::working_address(account_));
  EXPECT_EQ(webdav::list(account_, "/").size(), 1u);
}

TEST_F(NextcloudLayoutTest, CompleteAddressIsKept)
{
  account_.set_url(dav_address());
  EXPECT_EQ(webdav::working_address(account_), dav_address());
}

TEST_F(NextcloudLayoutTest,
       WrongPasswordIsReportedInsteadOfTryingOtherAddresses)
{
  account_.set_url(dav_address());
  account_.set_password("falsch");
  EXPECT_THROW(webdav::working_address(account_), webdav::Error);
}

TEST_F(NextcloudLayoutTest, AddressWithoutAnyWebDavIsAnError)
{
  account_.set_user("jemand-anderes");
  account_.set_url(server_->url());
  EXPECT_THROW(webdav::working_address(account_), webdav::Error);
}

TEST_F(WebDavTest, RemoteFunctionsReachTheServerThroughTheAccountName)
{
  write(remote_ / "ordner" / "brief.txt", "hallo");
  EXPECT_TRUE(ssh_exists(remote_path("ordner/brief.txt")));
  EXPECT_FALSE(ssh_exists(remote_path("ordner/fehlt.txt")));
  EXPECT_TRUE(ssh_is_directory(remote_path("ordner")));
  EXPECT_FALSE(ssh_is_directory(remote_path("ordner/brief.txt")));
  EXPECT_TRUE(ssh_mkdir_p(remote_path("a/b/c")));
  EXPECT_TRUE(fs::is_directory(remote_ / "a" / "b" / "c"));
  EXPECT_TRUE(ssh_rename(remote_path("ordner/brief.txt"),
                         remote_path("ordner/post.txt")));
  EXPECT_EQ(ssh_list_dir(remote_path("ordner")).size(), 1u);
  EXPECT_TRUE(ssh_remove_file(remote_path("ordner/post.txt")));
  EXPECT_TRUE(ssh_rmdir(remote_path("ordner")));
  EXPECT_FALSE(fs::exists(remote_ / "ordner"));
}

TEST_F(WebDavTest, TreeIsUploadedOnceAndThenLeftAlone)
{
  write(local_ / "oben.txt", "1");
  write(local_ / "tief" / "tiefer" / "unten.txt", "22");
  EXPECT_EQ(tu::run_sync(upload_item()), 2u);
  EXPECT_EQ(content_of(remote_ / "oben.txt"), "1");
  EXPECT_EQ(content_of(remote_ / "tief" / "tiefer" / "unten.txt"), "22");
  EXPECT_EQ(tu::run_sync(upload_item()), 0u)
      << "An unchanged tree was uploaded again.";
}

TEST_F(WebDavTest, ChangedFileIsUploadedAgain)
{
  write(local_ / "bericht.txt", "alt");
  set_age(local_ / "bericht.txt", std::chrono::hours(10));
  ASSERT_EQ(tu::run_sync(upload_item()), 1u);
  write(local_ / "bericht.txt", "neuer");
  EXPECT_EQ(tu::run_sync(upload_item()), 1u);
  EXPECT_EQ(content_of(remote_ / "bericht.txt"), "neuer");
}

TEST_F(WebDavTest, TreeIsDownloaded)
{
  write(remote_ / "oben.txt", "1");
  write(remote_ / "tief" / "unten.txt", "22");
  EXPECT_EQ(tu::run_sync(download_item()), 2u);
  EXPECT_EQ(content_of(local_ / "oben.txt"), "1");
  EXPECT_EQ(content_of(local_ / "tief" / "unten.txt"), "22");
  EXPECT_EQ(tu::run_sync(download_item()), 0u)
      << "An unchanged tree was downloaded again.";
}

TEST_F(
    WebDavTest,
    ATreeIsCopiedFromOnePlaceOfTheServerToAnother) // [WebDavTests.md#server-to-server]
{
  write(remote_ / "quelle" / "oben.txt", "1");
  write(remote_ / "quelle" / "tief" / "unten.bin", std::string(300000, 'x'));
  set_age(remote_ / "quelle" / "oben.txt", std::chrono::hours(30));
  fs::create_directories(remote_ / "ziel");
  const SyncItem item(L"Umzug", SyncItemType::Tree, remote_path("quelle"),
                      remote_path("ziel"), L"*");
  const auto transfer_files = [] {
    return std::ranges::count_if(
        fs::directory_iterator(fs::temp_directory_path()),
        [](const fs::directory_entry &entry) {
          return entry.path().filename().string().ends_with(
              "autofilesync-transfer.tmp");
        });
  };
  const auto left_before = transfer_files();

  EXPECT_EQ(tu::run_sync(item), 2u);

  EXPECT_EQ(content_of(remote_ / "ziel" / "oben.txt"), "1");
  EXPECT_EQ(content_of(remote_ / "ziel" / "tief" / "unten.bin"),
            std::string(300000, 'x'));
  EXPECT_EQ(
      file_time::to_time_t(fs::last_write_time(remote_ / "ziel" / "oben.txt")),
      file_time::to_time_t(
          fs::last_write_time(remote_ / "quelle" / "oben.txt")));
  EXPECT_EQ(content_of(remote_ / "quelle" / "oben.txt"), "1");
  EXPECT_EQ(transfer_files(), left_before)
      << "the local file a copy passes through was left behind";
  EXPECT_EQ(tu::run_sync(item), 0u) << "An unchanged tree was copied again.";
}

TEST_F(WebDavTest, DeletedSourceFileIsDeletedOnTheServer)
{
  write(local_ / "bleibt.txt", "1");
  write(local_ / "geht.txt", "2");
  SyncItem item = upload_item();
  item.delete_in_target(true);
  ASSERT_EQ(tu::run_sync(item), 2u);
  fs::remove(local_ / "geht.txt");
  tu::run_sync(item);
  EXPECT_TRUE(fs::exists(remote_ / "bleibt.txt"));
  EXPECT_FALSE(fs::exists(remote_ / "geht.txt"));
}

TEST_F(WebDavTest, FatherSonPrincipleKeepsTheReplacedVersionOnTheServer)
{
  write(local_ / "bericht.txt", "alt");
  set_age(local_ / "bericht.txt", std::chrono::hours(10));
  SyncItem item = upload_item();
  item.father_son_principle(true);
  ASSERT_EQ(tu::run_sync(item), 1u);
  write(local_ / "bericht.txt", "neuer");
  ASSERT_EQ(tu::run_sync(item), 1u);
  EXPECT_EQ(content_of(remote_ / "bericht.txt"), "neuer");
  EXPECT_EQ(content_of(remote_ / "bericht.txt.bak.1"), "alt");
}

TEST_F(
    WebDavTest,
    AFileItemDeletesNothingForAnAddressThatLeadsNowhere) // [WebDavTests.md#deletion-confirmed]
{
  write(local_ / "einzel.txt", "einzeln");
  SyncItem item(L"Einzel", SyncItemType::File,
                (local_ / "einzel.txt").wstring(), remote_path("einzel.txt"),
                L"*");
  item.two_way_sync(true);
  SyncState state(item.source(), item.target());
  ASSERT_EQ(tu::run_sync(item, state), 1u);
  const tu::ScopedDeleteMode permanent(DeleteMode::Permanent);
  const auto use_address = [&](const std::string &url) {
    const auto accounts = Config::instance().ssh_accounts_snapshot();
    for (std::size_t i = 0; i < accounts.size(); ++i)
      if (accounts[i].name() == ACCOUNT_NAME) {
        SshAccount changed = accounts[i];
        changed.set_url(url);
        ASSERT_TRUE(Config::instance().update_ssh_account(i, changed));
      }
  };
  SyncReport nowhere;

  use_address(server_->url() + "/gibt-es-nicht");
  {
    SyncReportGuard guard(&nowhere);
    tu::run_sync(item, state);
  }

  EXPECT_EQ(content_of(local_ / "einzel.txt"), "einzeln")
      << "a file nobody deleted was deleted on this side";
  EXPECT_EQ(nowhere.errors().size(), 1u);
  use_address(server_->url());
  EXPECT_EQ(tu::run_sync(item, state), 0u);
  EXPECT_TRUE(fs::exists(local_ / "einzel.txt"));
  webdav::remove(account_, "/einzel.txt");
  tu::run_sync(item, state);
  EXPECT_FALSE(fs::exists(local_ / "einzel.txt"))
      << "a real deletion on the server did not come back";
}

TEST_F(
    WebDavTest,
    AnAnswerThatIsNoXmlIsAnErrorAndOneWithoutAddressesNames) // [WebDavTests.md#nonsense]
{
  write(remote_ / "brief.txt", "hallo");
  const auto tell = [&](const std::string &answer) {
    http::Request request(server_->url() + "/__test/answer?status=207", "PUT");
    request.body(answer);
    request.expect_success(request.perform());
  };

  tell("das ist kein XML");
  EXPECT_THROW(webdav::stat(account_, "/brief.txt"), webdav::Error);
  tell("das ist kein XML");
  EXPECT_THROW(webdav::list(account_, "/"), webdav::Error);
  tell(R"(<d:multistatus xmlns:d="DAV:"><d:response/></d:multistatus>)");
  EXPECT_TRUE(webdav::list(account_, "/").empty())
      << "an entry without an address is none";

  EXPECT_EQ(webdav::list(account_, "/").size(), 1u)
      << "the next answer is taken as it comes";
}

TEST_F(
    WebDavTest,
    ARedirectIsFollowedAsAFolderAndAShortPartIsAnError) // [WebDavTests.md#redirect-and-short-part]
{
  fs::create_directories(remote_ / "ordner");
  write(remote_ / "film.bin", "0123456789");
  std::ofstream(local_ / "teil.bin", std::ios::binary) << std::string(10, '.');
  std::fstream out(local_ / "teil.bin",
                   std::ios::in | std::ios::out | std::ios::binary);
  const auto tell = [&](const std::string &answer,
                        const std::string &request_of = "") {
    http::Request request(server_->url() + "/__test/answer" + request_of,
                          "PUT");
    request.body(answer);
    request.expect_success(request.perform());
  };

  tell("", "?status=301");
  const auto folder = webdav::stat(account_, "/ordner");
  ASSERT_TRUE(folder.has_value());
  EXPECT_TRUE(folder->is_directory);
  tell("34", "?status=206&method=GET");
  EXPECT_THROW(webdav::download_range(account_, "/film.bin", out, 3, 4,
                                      [](std::uint64_t) {}),
               webdav::Error)
      << "two bytes are not the four that were asked for";
}

TEST_F(WebDavTest,
       TwoWaySyncCarriesChangesAndDeletionsBothWays) // [WebDavTests.md#two-way]
{
  write(local_ / "lokal.txt", "von hier");
  write(remote_ / "fern.txt", "von dort");
  SyncItem item = upload_item();
  item.two_way_sync(true);
  SyncState state(item.source(), item.target());
  tu::run_sync(item, state);
  EXPECT_EQ(content_of(remote_ / "lokal.txt"), "von hier");
  EXPECT_EQ(content_of(local_ / "fern.txt"), "von dort");
  EXPECT_EQ(tu::run_sync(item, state), 0u)
      << "A settled two-way pair was copied again.";

  const tu::ScopedDeleteMode permanent(DeleteMode::Permanent);
  fs::remove(local_ / "fern.txt");
  fs::remove(remote_ / "lokal.txt");
  tu::run_sync(item, state);
  EXPECT_FALSE(fs::exists(remote_ / "fern.txt"))
      << "The local deletion did not reach the server.";
  EXPECT_FALSE(fs::exists(local_ / "lokal.txt"))
      << "The deletion on the server did not come back.";
}

TEST_F(
    PlainWebDavTest,
    ServerWithoutTimeSupportStillSettlesOneWay) // [WebDavTests.md#PlainWebDavTest]
{
  write(local_ / "bericht.txt", "alt");
  set_age(local_ / "bericht.txt", std::chrono::hours(10));
  ASSERT_EQ(tu::run_sync(upload_item()), 1u);
  EXPECT_EQ(tu::run_sync(upload_item()), 0u)
      << "The file was uploaded again although nothing changed.";
  write(local_ / "bericht.txt", "neuer");
  EXPECT_EQ(tu::run_sync(upload_item()), 1u);
  EXPECT_EQ(content_of(remote_ / "bericht.txt"), "neuer");
}

TEST_F(
    PlainWebDavTest,
    ServerWithoutTimeSupportStillSettlesTwoWay) // [WebDavTests.md#PlainWebDavTest]
{
  write(local_ / "bericht.txt", "alt");
  set_age(local_ / "bericht.txt", std::chrono::hours(10));
  SyncItem item = upload_item();
  item.two_way_sync(true);
  SyncState state(item.source(), item.target());
  ASSERT_EQ(tu::run_sync(item, state), 1u);
  EXPECT_EQ(tu::run_sync(item, state), 0u)
      << "The upload time on the server was taken for a change.";
  EXPECT_EQ(content_of(local_ / "bericht.txt"), "alt");
}

} // namespace

TEST_F(
    WebDavTest,
    TheTransferLimitHoldsForAllUploadsTogether) // [WebDavTests.md#limit-in-sum]
{
  constexpr std::size_t FILE_SIZE = 30 * 1024;
  write(local_ / "eins.bin", std::string(FILE_SIZE, 'a'));
  write(local_ / "zwei.bin", std::string(FILE_SIZE, 'b'));
  Config::instance().settings().transfer_limit_kb(100);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  const auto upload = [this,
                       stop = Synchronize::current_stop()](const char *name) {
    const Synchronize::StopScope scope(stop); // [WebDavTests.md#limit-in-sum]
    EXPECT_EQ(webdav::upload(local_ / name, account_, std::string("/") + name),
              CopyResult::OK);
  };
  const auto start = std::chrono::steady_clock::now();

  std::thread first(upload, "eins.bin");
  std::thread second(upload, "zwei.bin");
  first.join();
  second.join();

  EXPECT_GE(std::chrono::steady_clock::now() - start,
            std::chrono::milliseconds(500))
      << "60 kB from two threads at 100 kB/s take 0.6 s";
  EXPECT_EQ(content_of(remote_ / "eins.bin"), std::string(FILE_SIZE, 'a'));
  EXPECT_EQ(content_of(remote_ / "zwei.bin"), std::string(FILE_SIZE, 'b'));
}

TEST_F(
    WebDavTest,
    TheTransferLimitHoldsForAllDownloadsTogether) // [WebDavTests.md#limit-in-sum]
{
  constexpr std::size_t FILE_SIZE = 30 * 1024;
  write(remote_ / "eins.bin", std::string(FILE_SIZE, 'a'));
  write(remote_ / "zwei.bin", std::string(FILE_SIZE, 'b'));
  Config::instance().settings().transfer_limit_kb(100);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  const auto download = [this,
                         stop = Synchronize::current_stop()](const char *name) {
    const Synchronize::StopScope scope(stop); // [WebDavTests.md#limit-in-sum]
    EXPECT_EQ(
        webdav::download(account_, std::string("/") + name, local_ / name),
        CopyResult::OK);
  };
  const auto start = std::chrono::steady_clock::now();

  std::thread first(download, "eins.bin");
  std::thread second(download, "zwei.bin");
  first.join();
  second.join();

  EXPECT_GE(std::chrono::steady_clock::now() - start,
            std::chrono::milliseconds(500))
      << "60 kB to two threads at 100 kB/s take 0.6 s";
  EXPECT_EQ(content_of(local_ / "eins.bin"), std::string(FILE_SIZE, 'a'));
  EXPECT_EQ(content_of(local_ / "zwei.bin"), std::string(FILE_SIZE, 'b'));
}

TEST_F(WebDavTest,
       AStopEndsALimitedTransferAtOnce) // [WebDavTests.md#limit-stop]
{
  write(local_ / "gross.bin", std::string(200 * 1024, 'x'));
  Config::instance().settings().transfer_limit_kb(10);
  std::thread stopper([] {
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    Synchronize::stop();
  });
  const auto start = std::chrono::steady_clock::now();

  EXPECT_NE(webdav::upload(local_ / "gross.bin", account_, "/gross.bin"),
            CopyResult::OK);

  stopper.join();
  EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(5))
      << "200 kB at 10 kB/s would take 20 s";
  Synchronize::start();
}

TEST_F(WebDavTest,
       AStopEndsADownloadAndIsNoError) // [WebDavTests.md#limit-stop]
{
  write(remote_ / "fern.bin", std::string(200 * 1024, 'f'));
  Config::instance().settings().transfer_limit_kb(10);
  std::thread stopper([] {
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    Synchronize::stop();
  });

  EXPECT_EQ(webdav::download(account_, "/fern.bin", local_ / "da.bin"),
            CopyResult::Stopped);

  stopper.join();
  Synchronize::start();
}

TEST_F(WebDavTest,
       APartOfAFileIsRead) // [WebDavTests.md#ranges]
{
  write(remote_ / "film.bin", "0123456789");
  std::ofstream(local_ / "teil.bin", std::ios::binary) << std::string(10, '.');
  std::fstream out(local_ / "teil.bin",
                   std::ios::in | std::ios::out | std::ios::binary);
  std::uint64_t reported = 0;

  EXPECT_TRUE(webdav::download_range(
      account_, "/film.bin", out, 3, 4,
      [&reported](std::uint64_t added) { reported += added; }));

  out.close();
  EXPECT_EQ(content_of(local_ / "teil.bin"), "...3456...");
  EXPECT_EQ(reported, 4u);
}

namespace {
class WholeFilesWebDavTest
    : public WebDavTest { // [WebDavTests.md#WholeFilesWebDavTest]
protected:
  bool server_reads_ranges() const override { return false; }
};
} // namespace

TEST_F(WholeFilesWebDavTest,
       AServerThatSendsTheWholeFileIsNamed) // [WebDavTests.md#ranges]
{
  write(remote_ / "film.bin", "0123456789");
  std::ofstream(local_ / "teil.bin", std::ios::binary) << std::string(10, '.');
  std::fstream out(local_ / "teil.bin",
                   std::ios::in | std::ios::out | std::ios::binary);

  EXPECT_THROW(std::ignore = webdav::download_range(account_, "/film.bin", out,
                                                    3, 4, [](std::uint64_t) {}),
               http::RangeIgnored);

  out.close();
  EXPECT_EQ(content_of(local_ / "teil.bin"), "..........")
      << "Bytes of the whole file were written into the part.";
}

TEST_F(
    WebDavTest,
    TheDirectoryDialogListsAFolderOfTheAccount) // [WebDavTests.md#directory-dialog]
{
  write(remote_ / "briefe" / "a.txt", "eins");
  write(remote_ / "bild.bin", "0123456789");
  SshDirInspector inspector(account_);
  const auto entry_of = [](const RemoteDirInfo &info, const std::string &name) {
    const auto found =
        std::ranges::find(info.entries, name, &RemoteDirEntry::name);
    return found == info.entries.end() ? nullptr : &*found;
  };

  const RemoteDirInfo top = inspector.inspect_dir("/");
  const RemoteDirInfo below = inspector.inspect_dir_recursive("/briefe");

  EXPECT_EQ(inspector.get_home_dir(), "/");
  EXPECT_TRUE(top.exists && top.is_directory) << top.error_message;
  EXPECT_TRUE(top.error_message.empty()) << top.error_message;
  ASSERT_EQ(top.entries.size(), 2u);
  const RemoteDirEntry *folder = entry_of(top, "briefe");
  const RemoteDirEntry *file = entry_of(top, "bild.bin");
  ASSERT_TRUE(folder != nullptr && file != nullptr);
  EXPECT_TRUE(folder->is_directory && !folder->is_regular_file);
  EXPECT_TRUE(file->is_regular_file && !file->is_directory);
  EXPECT_EQ(file->size_bytes, 10u);
  EXPECT_GT(file->raw_mtime, 0);
  ASSERT_EQ(below.entries.size(), 1u);
  EXPECT_EQ(below.entries.front().name, "a.txt");
}

TEST_F(
    WebDavTest,
    TheDirectoryDialogSaysWhyAFolderCannotBeListed) // [WebDavTests.md#directory-dialog]
{
  SshDirInspector inspector(account_);

  const RemoteDirInfo missing = inspector.inspect_dir("/gibt-es-nicht");

  EXPECT_FALSE(missing.exists);
  EXPECT_TRUE(missing.entries.empty());
  EXPECT_FALSE(missing.error_message.empty());
}

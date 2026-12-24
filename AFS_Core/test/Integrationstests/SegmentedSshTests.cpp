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
#include <gtest/gtest.h>
#include "AfsCommon.h"
#include "FileUtil.h"
#include "ScopedConfig.h"
#include "SshTest.h"
#include "TestPaths.h"
#include "WebDavTestServer.h"
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <thread>
#include <sys/stat.h>
import afs_core.config;
import afs_core.http_client;
import afs_core.parallel_sync;
import afs_core.ssh_host_key_verification;
import afs_core.sync_file_ssh;
import afs_core.sync_item;
import afs_core.synchronize;
import utilities.segmented_transfer;
import utilities.str_util;
import utilities.file_time;

#ifdef _UNIX // [SegmentedSshTests.md#SegmentedSshTest]

using namespace AFS_Core;
using namespace SSHTest;

namespace {

namespace fs = std::filesystem;
using std::chrono::milliseconds;
using util::string_to_wstring;

const std::string ACCOUNT_NAME = "localhost";
constexpr uint64_t KIB = 1024;
constexpr uint64_t FILE_SIZE = 1024 * KIB;
constexpr milliseconds PATIENCE{30000};

SshAccount test_account()
{
  SshAccount account;
  account.set_name(ACCOUNT_NAME);
  account.set_user(SSH_USER);
  account.set_host(SSH_HOST);
  account.set_password(SSH_PASSWORD);
  return account;
}

SegmentPolicy small_segments() // [SegmentedSshTests.md#small-segments]
{
  SegmentPolicy policy;
  policy.segment_size = 64 * KIB;
  policy.min_size = 256 * KIB;
  policy.min_remaining = std::chrono::seconds(0);
  return policy;
}

std::string patterned(uint64_t size) // [SegmentedSshTests.md#patterned]
{
  std::string content(size, '\0');
  for (uint64_t at = 0; at < size; ++at)
    content[at] = static_cast<char>((at * 31 + at / 4093) % 251);
  return content;
}

class SegmentedSshTest
    : public ::testing::Test { // [SegmentedSshTests.md#SegmentedSshTest]
protected:
  const fs::path root_ =
      fs::path(tu::test_temp_dir()) / "afs_segmented_ssh" /
      ::testing::UnitTest::GetInstance()->current_test_info()->name();
  const fs::path local_ = root_ / "lokal";
  const fs::path remote_ = root_ / "server";
  std::optional<tu::ScopedConfig> config_;

  void SetUp() override
  {
    SKIP_WITHOUT_SSH_SERVER();
    config_.emplace();
    Config::instance().add(test_account());
    fs::remove_all(root_);
    for (const fs::path &dir : {root_.parent_path(), root_, local_, remote_}) {
      fs::create_directories(dir);
      fs::permissions(
          dir, fs::perms::all); // [SyncSshToSshTests.md#both-sides-on-disk]
    }
    Config::instance().settings().parallel_sync(true);
    Config::instance().settings().worker_threads(2);
    Config::instance().settings().transfer_limit_kb(
        512); // [SegmentedSshTests.md#slowed-down]
    parallel_sync::set_segment_policy_for_test(small_segments());
    ssh_segmented_files = 0;
    ssh_helper_segments = 0;
    Synchronize::start();
  }

  void TearDown() override
  {
    if (Synchronize::has_instance())
      Synchronize::destroy();
    parallel_sync::set_segment_policy_for_test(std::nullopt);
    if (!config_)
      return;
    SSHTest::remove_remote_tree(
        remote_.string()); // [SyncSshToSshTests.md#clean-up-as-the-ssh-user]
    std::error_code ec;
    fs::remove_all(root_.parent_path(), ec);
    config_.reset();
    Synchronize::start();
  }

  static std::wstring on_server(const fs::path &path)
  {
    return string_to_wstring(ACCOUNT_NAME + ":" + path.string());
  }

  static void write(const fs::path &file, const std::string &content)
  {
    std::ofstream(file, std::ios::binary) << content;
    fs::permissions(file, fs::perms::owner_all | fs::perms::group_read |
                              fs::perms::group_write | fs::perms::others_read |
                              fs::perms::others_write);
  }

  static std::string content_of(const fs::path &file)
  {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
  }

  static void add_item(const std::wstring &name, const std::wstring &source,
                       const std::wstring &target)
  {
    SyncItem item(name, SyncItemType::Dir, source, target, L"");
    item.sync_cycle(0);
    Config::instance().add(item);
  }

  static bool synchronised()
  {
    Synchronize *sync = Synchronize::create(SyncType::Single);
    const auto give_up = std::chrono::steady_clock::now() + PATIENCE;
    while (!sync->finished() && std::chrono::steady_clock::now() < give_up)
      std::this_thread::sleep_for(milliseconds(10));
    return sync->finished();
  }

  static bool stopped_in_the_middle()
  {
    Synchronize *sync = Synchronize::create(SyncType::Single);
    std::this_thread::sleep_for(milliseconds(1500));
    Synchronize::stop();
    const auto give_up = std::chrono::steady_clock::now() + PATIENCE;
    while (!sync->finished() && std::chrono::steady_clock::now() < give_up)
      std::this_thread::sleep_for(milliseconds(10));
    return sync->finished();
  }

  static ino_t inode_of(const fs::path &file)
  {
    struct stat status{};
    return ::stat(file.c_str(), &status) == 0 ? status.st_ino : 0;
  }

  fs::path on_server_dir(
      const char *name) const // [SegmentedSshTests.md#server-to-server]
  {
    const fs::path dir = remote_ / name;
    fs::create_directories(dir);
    fs::permissions(dir, fs::perms::all);
    return dir;
  }

  static void
  through(const tu::SshFaultProxy &proxy) // [SegmentedSshTests.md#broken-line]
  {
    http::Request port(proxy.url() + "/__test/port", "GET");
    port.expect_success(port.perform());
    SshAccount account = test_account();
    std::string error;
    account.set_host_key(fetch_ssh_host_key(account, error).value_or(""));
    account.set_host("127.0.0.1");
    account.set_port(static_cast<std::uint16_t>(std::stoi(port.response())));
    account.set_name("leitung");
    Config::instance().add(account);
  }

  static void cut_after(const tu::SshFaultProxy &proxy,
                        const std::string &bytes)
  {
    http::Request cut(proxy.url() + "/__test/cut?" + bytes, "PUT");
    cut.expect_success(cut.perform());
  }

  static bool part_left_in(const fs::path &dir)
  {
    for (const fs::directory_entry &entry : fs::directory_iterator(dir))
      if (entry.path().wstring().ends_with(PART_SUFFIX))
        return true;
    return false;
  }
};

} // namespace

TEST_F(SegmentedSshTest,
       AnUploadInSegmentsArrivesIntact) // [SegmentedSshTests.md#intact]
{
  const std::string content = patterned(FILE_SIZE + 4711);
  write(local_ / "film.bin", content);
  fs::last_write_time(local_ / "film.bin", fs::file_time_type::clock::now() -
                                               std::chrono::hours(30));
  add_item(L"hoch", local_.wstring(), on_server(remote_));

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(content_of(remote_ / "film.bin") == content, true)
      << "the file on the server differs";
  EXPECT_EQ(ssh_segmented_files.load(), 1);
  EXPECT_GT(ssh_helper_segments.load(), 0) << "no helper took a segment";
  EXPECT_FALSE(part_left_in(remote_));
  EXPECT_EQ(file_time::to_time_t(fs::last_write_time(remote_ / "film.bin")),
            file_time::to_time_t(fs::last_write_time(local_ / "film.bin")));
}

TEST_F(SegmentedSshTest,
       ADownloadInSegmentsArrivesIntact) // [SegmentedSshTests.md#intact]
{
  const std::string content = patterned(FILE_SIZE + 4711);
  write(remote_ / "film.bin", content);
  add_item(L"herunter", on_server(remote_), local_.wstring());

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(content_of(local_ / "film.bin") == content, true)
      << "the downloaded file differs";
  EXPECT_EQ(ssh_segmented_files.load(), 1);
  EXPECT_GT(ssh_helper_segments.load(), 0) << "no helper took a segment";
  EXPECT_FALSE(part_left_in(local_));
}

TEST_F(SegmentedSshTest,
       ASmallFileIsCopiedInOnePiece) // [SegmentedSshTests.md#one-piece]
{
  const std::string content = patterned(100 * KIB);
  write(local_ / "klein.bin", content);
  add_item(L"hoch", local_.wstring(), on_server(remote_));

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(content_of(remote_ / "klein.bin") == content, true);
  EXPECT_EQ(ssh_segmented_files.load(), 0);
}

TEST_F(SegmentedSshTest,
       WithOneItemAtATimeNothingIsSegmented) // [SegmentedSshTests.md#one-piece]
{
  Config::instance().settings().parallel_sync(false);
  Config::instance().settings().transfer_limit_kb(0);
  const std::string content = patterned(FILE_SIZE);
  write(local_ / "film.bin", content);
  add_item(L"hoch", local_.wstring(), on_server(remote_));

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(content_of(remote_ / "film.bin") == content, true);
  EXPECT_EQ(ssh_segmented_files.load(), 0);
}

TEST_F(
    SegmentedSshTest,
    ASecondItemOnTheAccountLeavesNoRoomForAHelper) // [SegmentedSshTests.md#account-bound]
{
  const std::string content = patterned(FILE_SIZE);
  fs::create_directories(local_ / "eins");
  fs::create_directories(local_ / "zwei");
  write(local_ / "eins" / "film.bin", content);
  write(local_ / "zwei" / "film.bin", content);
  add_item(L"eins", (local_ / "eins").wstring(), on_server(remote_ / "eins"));
  add_item(L"zwei", (local_ / "zwei").wstring(), on_server(remote_ / "zwei"));

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(content_of(remote_ / "eins" / "film.bin") == content, true);
  EXPECT_EQ(content_of(remote_ / "zwei" / "film.bin") == content, true);
  EXPECT_EQ(ssh_segmented_files.load(), 2);
  EXPECT_EQ(ssh_helper_segments.load(), 0)
      << "a third connection was opened on an account that bears two";
}

TEST_F(
    SegmentedSshTest,
    AnUploadInSegmentsWritesIntoTheFileThatIsThere) // [SegmentedSshTests.md#in-place]
{
  const std::string content = patterned(FILE_SIZE);
  write(local_ / "film.bin", content);
  write(remote_ / "film.bin", "alter Stand");
  fs::last_write_time(remote_ / "film.bin", fs::file_time_type::clock::now() -
                                                std::chrono::hours(30));
  const ino_t file_before = inode_of(remote_ / "film.bin");
  add_item(L"hoch", local_.wstring(), on_server(remote_));

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(ssh_segmented_files.load(), 1);
  EXPECT_EQ(content_of(remote_ / "film.bin") == content, true);
  EXPECT_EQ(inode_of(remote_ / "film.bin"), file_before)
      << "the target was replaced by a new file";
}

TEST_F(SegmentedSshTest,
       AStoppedUploadLeavesNoHalfFile) // [SegmentedSshTests.md#stop]
{
  write(local_ / "film.bin", patterned(4 * FILE_SIZE));
  add_item(L"hoch", local_.wstring(), on_server(remote_));

  ASSERT_TRUE(stopped_in_the_middle());

  EXPECT_EQ(ssh_segmented_files.load(), 1) << "the stop came too early or late";
  EXPECT_FALSE(fs::exists(remote_ / "film.bin"));
  EXPECT_FALSE(part_left_in(remote_));
}

TEST_F(
    SegmentedSshTest,
    AStoppedUploadThroughAPartFileKeepsTheOldFile) // [SegmentedSshTests.md#stop-pinned]
{
  SshAccount pinned = test_account();
  std::string error;
  const std::optional<std::string> key = fetch_ssh_host_key(pinned, error);
  ASSERT_TRUE(key.has_value()) << error;
  pinned.set_host_key(*key);
  pinned.set_name("angeheftet");
  Config::instance().add(pinned);
  write(local_ / "film.bin", patterned(4 * FILE_SIZE));
  write(remote_ / "film.bin", "alter Stand");
  fs::last_write_time(remote_ / "film.bin", fs::file_time_type::clock::now() -
                                                std::chrono::hours(30));
  add_item(L"hoch", local_.wstring(),
           string_to_wstring("angeheftet:" + remote_.string()));

  ASSERT_TRUE(stopped_in_the_middle());

  EXPECT_EQ(ssh_segmented_files.load(), 1) << "the stop came too early or late";
  EXPECT_EQ(content_of(remote_ / "film.bin"), "alter Stand");
  EXPECT_FALSE(part_left_in(remote_));
}

TEST_F(
    SegmentedSshTest,
    ACopyFromServerToServerInSegmentsArrivesIntact) // [SegmentedSshTests.md#server-to-server]
{
  const fs::path from = on_server_dir("von"), to = on_server_dir("nach");
  const std::string content = patterned(FILE_SIZE + 4711);
  write(from / "film.bin", content);
  fs::last_write_time(from / "film.bin", fs::file_time_type::clock::now() -
                                             std::chrono::hours(30));
  add_item(L"quer", on_server(from), on_server(to));

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(content_of(to / "film.bin") == content, true)
      << "the file on the target server differs";
  EXPECT_EQ(ssh_segmented_files.load(), 1);
  EXPECT_GT(ssh_helper_segments.load(), 0) << "no helper took a segment";
  EXPECT_FALSE(part_left_in(to));
  EXPECT_EQ(file_time::to_time_t(fs::last_write_time(to / "film.bin")),
            file_time::to_time_t(fs::last_write_time(from / "film.bin")));
}

TEST_F(
    SegmentedSshTest,
    ACopyFromServerToServerWritesIntoTheFileThatIsThere) // [SegmentedSshTests.md#in-place]
{
  const fs::path from = on_server_dir("von"), to = on_server_dir("nach");
  const std::string content = patterned(FILE_SIZE);
  write(from / "film.bin", content);
  write(to / "film.bin", "alter Stand");
  fs::last_write_time(to / "film.bin", fs::file_time_type::clock::now() -
                                           std::chrono::hours(30));
  const ino_t file_before = inode_of(to / "film.bin");
  add_item(L"quer", on_server(from), on_server(to));

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(ssh_segmented_files.load(), 1);
  EXPECT_EQ(content_of(to / "film.bin") == content, true);
  EXPECT_EQ(inode_of(to / "film.bin"), file_before)
      << "the target was replaced by a new file";
}

TEST_F(
    SegmentedSshTest,
    AHelperBetweenServersNeedsRoomOnBothAccounts) // [SegmentedSshTests.md#both-accounts]
{
  SshAccount second = test_account();
  second.set_name("zweites");
  Config::instance().add(second);
  const fs::path from = on_server_dir("von"), to = on_server_dir("nach"),
                 beside = on_server_dir("daneben");
  const std::string content = patterned(FILE_SIZE);
  write(from / "film.bin", content);
  write(local_ / "film.bin", content);
  add_item(L"quer", on_server(from),
           string_to_wstring("zweites:" + to.string()));
  add_item(L"hoch", local_.wstring(),
           string_to_wstring("zweites:" + beside.string()));

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(content_of(to / "film.bin") == content, true);
  EXPECT_EQ(content_of(beside / "film.bin") == content, true);
  EXPECT_EQ(ssh_segmented_files.load(), 2);
  EXPECT_EQ(ssh_helper_segments.load(), 0)
      << "a helper was called although the target account bears no more";
}

TEST_F(
    SegmentedSshTest,
    AStoppedCopyFromServerToServerLeavesNoHalfFile) // [SegmentedSshTests.md#stop]
{
  const fs::path from = on_server_dir("von"), to = on_server_dir("nach");
  write(from / "film.bin", patterned(4 * FILE_SIZE));
  add_item(L"quer", on_server(from), on_server(to));

  ASSERT_TRUE(stopped_in_the_middle());

  EXPECT_EQ(ssh_segmented_files.load(), 1) << "the stop came too early or late";
  EXPECT_FALSE(fs::exists(to / "film.bin"));
  EXPECT_FALSE(part_left_in(to));
}

TEST_F(
    SegmentedSshTest,
    AnUploadInSegmentsTheLineBreaksKeepsTheOldFileAndIsMadeUpFor) // [SegmentedSshTests.md#broken-line]
{
  const tu::SshFaultProxy proxy;
  ASSERT_TRUE(proxy.running());
  through(proxy);
  const std::string content = patterned(2 * FILE_SIZE);
  write(local_ / "film.bin", content);
  write(remote_ / "film.bin", "alter Stand");
  fs::last_write_time(remote_ / "film.bin", fs::file_time_type::clock::now() -
                                                std::chrono::hours(30));
  add_item(L"hoch", local_.wstring(),
           string_to_wstring("leitung:" + remote_.string()));
  cut_after(proxy, "up=700000");

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(ssh_segmented_files.load(), 1) << "the cut came too early";
  EXPECT_EQ(content_of(remote_ / "film.bin"), "alter Stand");
  Synchronize::destroy();
  ASSERT_TRUE(synchronised());
  EXPECT_EQ(content_of(remote_ / "film.bin") == content, true)
      << "the file on the server differs";
  EXPECT_FALSE(part_left_in(remote_));
}

TEST_F(
    SegmentedSshTest,
    ADownloadInSegmentsTheLineBreaksKeepsTheOldFileAndIsMadeUpFor) // [SegmentedSshTests.md#broken-line]
{
  const tu::SshFaultProxy proxy;
  ASSERT_TRUE(proxy.running());
  through(proxy);
  const std::string content = patterned(2 * FILE_SIZE);
  write(remote_ / "film.bin", content);
  write(local_ / "film.bin", "alter Stand");
  fs::last_write_time(local_ / "film.bin", fs::file_time_type::clock::now() -
                                               std::chrono::hours(30));
  add_item(L"herunter", string_to_wstring("leitung:" + remote_.string()),
           local_.wstring());
  cut_after(proxy, "down=700000");

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(ssh_segmented_files.load(), 1) << "the cut came too early";
  EXPECT_EQ(content_of(local_ / "film.bin"), "alter Stand");
  EXPECT_FALSE(part_left_in(local_));
  Synchronize::destroy();
  ASSERT_TRUE(synchronised());
  EXPECT_EQ(content_of(local_ / "film.bin") == content, true)
      << "the downloaded file differs";
  EXPECT_FALSE(part_left_in(local_));
}

#endif

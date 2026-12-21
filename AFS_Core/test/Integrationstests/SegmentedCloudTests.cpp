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
#include "TestPaths.h"
#include "WebDavTestServer.h"
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
import afs_core.config;
import afs_core.http_client;
import afs_core.parallel_sync;
import afs_core.sync_file_ssh;
import afs_core.sync_item;
import afs_core.synchronize;
import utilities.segmented_transfer;
import utilities.str_util;
import utilities.file_time;

using namespace AFS_Core;

namespace {

namespace fs = std::filesystem;
using std::chrono::milliseconds;
using util::string_to_wstring;

constexpr uint64_t KIB = 1024;
constexpr uint64_t FILE_SIZE = 1024 * KIB;
constexpr milliseconds PATIENCE{30000};

SegmentPolicy small_segments() // [SegmentedSshTests.md#small-segments]
{
  SegmentPolicy policy;
  policy.segment_size = 64 * KIB;
  policy.min_size = 256 * KIB;
  policy.min_remaining = std::chrono::seconds(0);
  return policy;
}

std::string lettered(uint64_t size) // [SegmentedCloudTests.md#lettered]
{
  std::string content(size, '\0');
  for (uint64_t at = 0; at < size; ++at)
    content[at] = static_cast<char>('a' + (at * 7 + at / 4093) % 26);
  return content;
}

class SegmentedCloudTest
    : public ::testing::Test { // [SegmentedCloudTests.md#SegmentedCloudTest]
protected:
  const fs::path root_ =
      fs::path(tu::test_temp_dir()) / "afs_segmented_cloud" /
      ::testing::UnitTest::GetInstance()->current_test_info()->name();
  const fs::path local_ = root_ / "lokal";
  const fs::path remote_ = root_ / "server";
  std::optional<tu::ScopedConfig> config_;

  void prepare()
  {
    config_.emplace();
    fs::remove_all(root_);
    fs::create_directories(local_);
    fs::create_directories(remote_);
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
    std::error_code ec;
    fs::remove_all(root_.parent_path(), ec);
    config_.reset();
    Synchronize::start();
  }

  static void write(const fs::path &file, const std::string &content)
  {
    std::ofstream(file, std::ios::binary) << content;
  }

  static std::string content_of(const fs::path &file)
  {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
  }

  static void add_item(const std::wstring &source, const std::wstring &target)
  {
    SyncItem item(L"wolke", SyncItemType::Tree, source, target, L"*");
    item.sync_cycle(0);
    Config::instance().add(item);
  }

  static bool finished(Synchronize *sync)
  {
    const auto give_up = std::chrono::steady_clock::now() + PATIENCE;
    while (!sync->finished() && std::chrono::steady_clock::now() < give_up)
      std::this_thread::sleep_for(milliseconds(10));
    return sync->finished();
  }

  static bool synchronised()
  {
    return finished(Synchronize::create(SyncType::Single));
  }

  static bool stopped_in_the_middle()
  {
    Synchronize *sync = Synchronize::create(SyncType::Single);
    std::this_thread::sleep_for(milliseconds(1500));
    Synchronize::stop();
    return finished(sync);
  }

  static bool part_left_in(const fs::path &dir)
  {
    for (const fs::directory_entry &entry : fs::directory_iterator(dir))
      if (entry.path().wstring().ends_with(PART_SUFFIX))
        return true;
    return false;
  }
};

class SegmentedWebDavTest
    : public SegmentedCloudTest { // [SegmentedCloudTests.md#SegmentedCloudTest]
protected:
  std::unique_ptr<tu::WebDavTestServer> server_;

  virtual bool server_reads_ranges() const { return true; }

  void SetUp() override
  {
    prepare();
    server_ = std::make_unique<tu::WebDavTestServer>(remote_, true, false,
                                                     server_reads_ranges());
    if (!server_->running())
      GTEST_SKIP()
          << "The WebDAV test server could not be started (needs python3).";
    SshAccount account;
    account.set_name("wolke");
    account.set_url(server_->url());
    account.set_user(tu::WebDavTestServer::USER);
    account.set_password(tu::WebDavTestServer::PASSWORD);
    Config::instance().add(account);
  }

  void TearDown() override
  {
    SegmentedCloudTest::TearDown();
    server_.reset();
  }
};

class WholeFilesServerTest
    : public SegmentedWebDavTest { // [SegmentedCloudTests.md#range-ignored]
protected:
  bool server_reads_ranges() const override { return false; }
};

class SegmentedS3Test
    : public SegmentedCloudTest { // [SegmentedCloudTests.md#SegmentedCloudTest]
protected:
  std::unique_ptr<tu::S3TestServer> server_;
  const std::string bucket_ = tu::S3TestServer::BUCKET;

  void SetUp() override
  {
    prepare();
    server_ = std::make_unique<tu::S3TestServer>(0);
    if (!server_->running())
      GTEST_SKIP()
          << "The S3 test server could not be started (needs python3).";
    SshAccount account;
    account.set_name("eimer");
    account.set_s3(true);
    account.set_url(server_->url());
    account.set_region(tu::S3TestServer::REGION);
    account.set_user(tu::S3TestServer::ACCESS_KEY);
    account.set_password(tu::S3TestServer::SECRET_KEY);
    Config::instance().add(account);
  }

  void TearDown() override
  {
    SegmentedCloudTest::TearDown();
    server_.reset();
  }

  std::wstring in_bucket(const std::string &key) const
  {
    return string_to_wstring("eimer:/" + bucket_ + "/" + key);
  }

  void put_on_server(const std::string &key, const std::string &content) const
  {
    http::Request request(
        server_->url() + "/__test/files/" + bucket_ + "/" + key, "PUT");
    request.body(content);
    request.expect_success(request.perform());
  }

  std::map<std::string, std::string> on_server() const // [S3Tests.md#on_server]
  {
    http::Request request(server_->url() + "/__test/files", "GET");
    request.expect_success(request.perform());
    boost::property_tree::ptree files;
    std::istringstream json(request.response());
    boost::property_tree::read_json(json, files);
    std::map<std::string, std::string> found;
    for (const auto &[key, file] : files)
      found[file.get<std::string>("path")] = file.get<std::string>("content");
    return found;
  }

  std::string open_uploads() const // [SegmentedCloudTests.md#open-uploads]
  {
    http::Request request(server_->url() + "/__test/uploads", "GET");
    request.expect_success(request.perform());
    return request.response();
  }
};

} // namespace

TEST_F(SegmentedWebDavTest,
       ADownloadInRangesArrivesIntact) // [SegmentedCloudTests.md#intact]
{
  const std::string content = lettered(FILE_SIZE + 4711);
  write(remote_ / "film.bin", content);
  fs::last_write_time(remote_ / "film.bin", fs::file_time_type::clock::now() -
                                                std::chrono::hours(30));
  add_item(L"wolke:/", local_.wstring());

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(content_of(local_ / "film.bin") == content, true)
      << "the downloaded file differs";
  EXPECT_EQ(ssh_segmented_files.load(), 1);
  EXPECT_GT(ssh_helper_segments.load(), 0) << "no helper took a range";
  EXPECT_FALSE(part_left_in(local_));
  EXPECT_EQ(file_time::to_time_t(fs::last_write_time(local_ / "film.bin")),
            file_time::to_time_t(fs::last_write_time(remote_ / "film.bin")));
}

TEST_F(SegmentedWebDavTest,
       ASmallFileIsFetchedInOnePiece) // [SegmentedCloudTests.md#one-piece]
{
  write(remote_ / "klein.bin", lettered(100 * KIB));
  add_item(L"wolke:/", local_.wstring());

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(content_of(local_ / "klein.bin"), lettered(100 * KIB));
  EXPECT_EQ(ssh_segmented_files.load(), 0);
}

TEST_F(SegmentedWebDavTest,
       AnUploadGoesInOnePiece) // [SegmentedCloudTests.md#one-piece]
{
  const std::string content = lettered(FILE_SIZE);
  write(local_ / "film.bin", content);
  add_item(local_.wstring(), L"wolke:/");

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(content_of(remote_ / "film.bin") == content, true);
  EXPECT_EQ(ssh_segmented_files.load(), 0);
}

TEST_F(SegmentedWebDavTest,
       AStoppedDownloadKeepsTheOldFile) // [SegmentedCloudTests.md#stop]
{
  write(remote_ / "film.bin", lettered(4 * FILE_SIZE));
  write(local_ / "film.bin", "alter Stand");
  fs::last_write_time(local_ / "film.bin", fs::file_time_type::clock::now() -
                                               std::chrono::hours(30));
  add_item(L"wolke:/", local_.wstring());

  ASSERT_TRUE(stopped_in_the_middle());

  EXPECT_EQ(ssh_segmented_files.load(), 1) << "the stop came too early or late";
  EXPECT_EQ(content_of(local_ / "film.bin"), "alter Stand");
  EXPECT_FALSE(part_left_in(local_));
}

TEST_F(
    WholeFilesServerTest,
    AServerThatKnowsNoRangesStillDeliversTheFile) // [SegmentedCloudTests.md#range-ignored]
{
  const std::string content = lettered(FILE_SIZE);
  write(remote_ / "film.bin", content);
  add_item(L"wolke:/", local_.wstring());

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(content_of(local_ / "film.bin") == content, true)
      << "the downloaded file differs";
  EXPECT_EQ(ssh_helper_segments.load(), 0);
  EXPECT_FALSE(part_left_in(local_));
}

TEST_F(SegmentedS3Test,
       ADownloadInRangesArrivesIntact) // [SegmentedCloudTests.md#intact]
{
  const std::string content = lettered(FILE_SIZE + 4711);
  put_on_server("daten/film.bin", content);
  add_item(in_bucket("daten"), local_.wstring());

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(content_of(local_ / "film.bin") == content, true)
      << "the downloaded file differs";
  EXPECT_EQ(ssh_segmented_files.load(), 1);
  EXPECT_GT(ssh_helper_segments.load(), 0) << "no helper took a range";
  EXPECT_FALSE(part_left_in(local_));
}

TEST_F(SegmentedS3Test,
       AnUploadInPartsArrivesIntact) // [SegmentedCloudTests.md#parts]
{
  const std::string content = lettered(FILE_SIZE + 4711);
  write(local_ / "film.bin", content);
  add_item(local_.wstring(), in_bucket("daten"));

  ASSERT_TRUE(synchronised());

  EXPECT_EQ(on_server()[bucket_ + "/daten/film.bin"] == content, true)
      << "the file in the bucket differs";
  EXPECT_EQ(ssh_segmented_files.load(), 1);
  EXPECT_GT(ssh_helper_segments.load(), 0) << "no helper sent a part";
  EXPECT_EQ(open_uploads(), "0");
}

TEST_F(SegmentedS3Test,
       AStoppedUploadKeepsTheOldFile) // [SegmentedCloudTests.md#old-object]
{
  write(local_ / "film.bin", "alter Stand");
  fs::last_write_time(local_ / "film.bin", fs::file_time_type::clock::now() -
                                               std::chrono::hours(30));
  add_item(local_.wstring(), in_bucket("daten"));
  ASSERT_TRUE(synchronised());
  ASSERT_EQ(on_server()[bucket_ + "/daten/film.bin"], "alter Stand");
  Synchronize::destroy();
  write(local_ / "film.bin", lettered(4 * FILE_SIZE));

  ASSERT_TRUE(stopped_in_the_middle());

  EXPECT_EQ(ssh_segmented_files.load(), 1) << "the stop came too early or late";
  EXPECT_EQ(on_server()[bucket_ + "/daten/film.bin"], "alter Stand")
      << "the stop removed the file the bucket had";
}

TEST_F(SegmentedS3Test,
       AStoppedUploadIsAbandoned) // [SegmentedCloudTests.md#open-uploads]
{
  write(local_ / "film.bin", lettered(4 * FILE_SIZE));
  add_item(local_.wstring(), in_bucket("daten"));

  ASSERT_TRUE(stopped_in_the_middle());

  EXPECT_EQ(ssh_segmented_files.load(), 1) << "the stop came too early or late";
  EXPECT_EQ(open_uploads(), "0") << "the parts sent stay stored in the bucket";
  EXPECT_FALSE(on_server().contains(bucket_ + "/daten/film.bin"))
      << "a half file shows in the bucket";
}

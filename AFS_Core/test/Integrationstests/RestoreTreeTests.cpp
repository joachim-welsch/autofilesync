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
#include "AfsCommon.h"
#include <algorithm>
#include "FileUtil.h"
#include "SyncRunner.h"
#include "TestPaths.h"
#include <atomic>
#include <stop_token>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
import afs_core.age;
import afs_core.config;
import afs_core.encryption_key;
import afs_core.restore_tree;
import afs_core.synchronize;
import afs_core.target_encryption;
import utilities.file_time;
import utilities.translation;

using namespace AFS_Core;

namespace {

namespace fs = std::filesystem;
using std::string;
using std::chrono::seconds;

class RestoreTreeTest
    : public ::testing::Test { // [RestoreTreeTests.md#RestoreTreeTest]
protected:
  const fs::path root_ = fs::path(TestPaths::scratch_dir()) / "restore_tree";
  const fs::path source_dir_ = root_ / "source";
  const fs::path target_dir_ = root_ / "target";
  const fs::path back_dir_ = root_ / "zurueck";
  const std::stop_token go_;

  void SetUp() override
  {
    fs::remove_all(root_);
    fs::create_directories(source_dir_);
    fs::create_directories(target_dir_);
    fs::remove(encryption_key::identity_file());
    Config::instance().reset();
    Synchronize::start();
    ASSERT_TRUE(encryption_key::create());
  }
  void TearDown() override
  {
    Config::instance().reset();
    fs::remove(encryption_key::identity_file());
    std::error_code ec;
    fs::remove_all(root_, ec);
  }
  SyncItem encrypted_tree() const
  {
    SyncItem si;
    si.sync_cycle(0);
    si.sync_item_type(SyncItemType::Tree);
    si.source(source_dir_.wstring());
    si.target(target_dir_.wstring());
    si.encrypt_target(true);
    si.sync_empty_files(true);
    return si;
  }
  static string read(const fs::path &file)
  {
    return (std::ostringstream()
            << std::ifstream(file, std::ios::binary).rdbuf())
        .str();
  }
  TreeRestoreResult restore(bool with_versions = false) const
  {
    return restore_tree::run(target_dir_.wstring(), back_dir_, with_versions,
                             go_);
  }
};

} // namespace

TEST_F(
    RestoreTreeTest,
    AWholeEncryptedTargetComesBackReadableWithItsFoldersAndTimes) // [RestoreTreeTests.md#whole]
{
  tu::write_text_file(source_dir_ / "brief.txt", "streng geheim",
                      seconds(7200));
  tu::write_text_file(source_dir_ / "leer.txt", "", seconds(3600));
  tu::write_text_file(source_dir_ / "bilder" / "2024" / "gross.bin",
                      string(3 * age::CHUNK_BYTES + 7, 'x'), seconds(3600));
  fs::create_directories(source_dir_ / "leerer-ordner");
  ASSERT_EQ(tu::run_sync(encrypted_tree()), 3u);
  std::vector<std::wstring> seen;

  const TreeRestoreResult result = restore_tree::run(
      target_dir_.wstring(), back_dir_, false, go_,
      [&](const std::wstring &file) { seen.push_back(file); });

  EXPECT_TRUE(result.complete())
      << (result.failures.empty()
              ? std::string()
              : util::wstring_to_string(result.failures[0]));
  EXPECT_EQ(result.decrypted, 3u);
  EXPECT_EQ(result.copied + result.existing + result.versions_left, 0u);
  EXPECT_EQ(read(back_dir_ / "brief.txt"), "streng geheim");
  EXPECT_EQ(read(back_dir_ / "leer.txt"), "");
  EXPECT_EQ(fs::file_size(back_dir_ / "bilder" / "2024" / "gross.bin"),
            3 * age::CHUNK_BYTES + 7);
  EXPECT_TRUE(file_time::equal(fs::last_write_time(back_dir_ / "brief.txt"),
                               fs::last_write_time(source_dir_ / "brief.txt")));
  EXPECT_EQ(seen.size(), 3u);
  EXPECT_NE(std::ranges::find(seen, L"bilder/2024/gross.bin"), seen.end());
  EXPECT_TRUE(target_encryption::encrypted_file(target_dir_ / "brief.txt"))
      << "the target itself is not touched";
}

TEST_F(
    RestoreTreeTest,
    PlainFilesComeAlongAndEarlierVersionsOnlyWhenAskedFor) // [RestoreTreeTests.md#mixed]
{
  tu::write_text_file(source_dir_ / "brief.txt", "erste Fassung",
                      seconds(3600));
  SyncItem si = encrypted_tree();
  si.father_son_principle(true);
  ASSERT_EQ(tu::run_sync(si), 1u);
  tu::write_text_file(source_dir_ / "brief.txt", "zweite Fassung, laenger");
  ASSERT_EQ(tu::run_sync(si), 1u);
  tu::write_text_file(target_dir_ / "liesmich.txt",
                      "lag schon unverschluesselt im Ziel");
  tu::write_text_file(target_dir_ / "halb.txt.afs-part",
                      "Rest eines abgebrochenen Uploads");

  const TreeRestoreResult current = restore();
  EXPECT_TRUE(current.complete());
  EXPECT_EQ(current.decrypted, 1u);
  EXPECT_EQ(current.copied, 1u);
  EXPECT_EQ(current.versions_left, 1u);
  EXPECT_EQ(read(back_dir_ / "brief.txt"), "zweite Fassung, laenger");
  EXPECT_EQ(read(back_dir_ / "liesmich.txt"),
            "lag schon unverschluesselt im Ziel");
  EXPECT_FALSE(fs::exists(back_dir_ / "brief.txt.bak.1"));
  EXPECT_FALSE(fs::exists(back_dir_ / "halb.txt.afs-part"));

  const TreeRestoreResult with_versions = restore(true);
  EXPECT_EQ(with_versions.decrypted, 1u) << "only the version is new";
  EXPECT_EQ(with_versions.existing, 2u);
  EXPECT_EQ(read(back_dir_ / "brief.txt.bak.1"), "erste Fassung");
}

TEST_F(RestoreTreeTest,
       WhatIsAlreadyThereIsNeverReplaced) // [RestoreTreeTests.md#existing]
{
  tu::write_text_file(source_dir_ / "brief.txt", "aus der Sicherung",
                      seconds(3600));
  tu::write_text_file(source_dir_ / "neu.txt", "fehlte noch", seconds(3600));
  ASSERT_EQ(tu::run_sync(encrypted_tree()), 2u);
  tu::write_text_file(back_dir_ / "brief.txt", "inzwischen weitergeschrieben");

  const TreeRestoreResult result = restore();

  EXPECT_TRUE(result.complete());
  EXPECT_EQ(result.decrypted, 1u);
  EXPECT_EQ(result.existing, 1u);
  EXPECT_EQ(read(back_dir_ / "brief.txt"), "inzwischen weitergeschrieben");
  EXPECT_EQ(read(back_dir_ / "neu.txt"), "fehlte noch");
}

TEST_F(
    RestoreTreeTest,
    ADamagedFileAndOneOfAnotherKeyAreNamedAndTheRestComesBack) // [RestoreTreeTests.md#failures]
{
  tu::write_text_file(source_dir_ / "a.txt", "heil", seconds(3600));
  tu::write_text_file(source_dir_ / "b.bin", string(2 * age::CHUNK_BYTES, 'x'),
                      seconds(3600));
  ASSERT_EQ(tu::run_sync(encrypted_tree()), 2u);
  fs::resize_file(target_dir_ / "b.bin",
                  fs::file_size(target_dir_ / "b.bin") - 9);
  std::istringstream plain("fremd");
  std::ofstream foreign(target_dir_ / "c.txt", std::ios::binary);
  ASSERT_EQ(age::encrypt(plain, foreign,
                         *age::recipient_of(*age::generate_identity())),
            age::Result::OK);
  foreign.close();

  const TreeRestoreResult result = restore();

  EXPECT_FALSE(result.complete());
  EXPECT_EQ(result.decrypted, 1u);
  EXPECT_EQ(result.failed, 2u);
  ASSERT_EQ(result.failures.size(), 2u);
  EXPECT_EQ(read(back_dir_ / "a.txt"), "heil");
  EXPECT_FALSE(fs::exists(back_dir_ / "b.bin")) << "no half file";
  EXPECT_FALSE(fs::exists(back_dir_ / "c.txt"))
      << "an encrypted file must not pass for a restored one";
  for (const fs::directory_entry &entry : fs::directory_iterator(back_dir_))
    EXPECT_EQ(entry.path().extension(), ".txt")
        << "a file of the restoring was left behind: " << entry.path();
}

TEST_F(
    RestoreTreeTest,
    WithoutTheKeyOrWithFoldersInsideEachOtherNothingIsStarted) // [RestoreTreeTests.md#refusal]
{
  tu::write_text_file(source_dir_ / "a.txt", "heil", seconds(3600));
  ASSERT_EQ(tu::run_sync(encrypted_tree()), 1u);

  EXPECT_EQ(restore_tree::run(target_dir_.wstring(), target_dir_ / "zurueck",
                              false, go_)
                .refusal,
            translation::translate("restore_tree_folders_overlap"));
  EXPECT_EQ(restore_tree::run(target_dir_.wstring(), root_, false, go_).refusal,
            translation::translate("restore_tree_folders_overlap"));
  EXPECT_EQ(restore_tree::run((root_ / "gibt-es-nicht").wstring(), back_dir_,
                              false, go_)
                .refusal,
            translation::translate("restore_tree_no_source"));
  fs::remove(encryption_key::identity_file());
  EXPECT_EQ(restore().refusal,
            translation::translate("encryption_key_secret_missing"));
  EXPECT_FALSE(fs::exists(back_dir_));
  EXPECT_FALSE(fs::exists(target_dir_ / "zurueck"));
}

TEST_F(RestoreTreeTest, AStopRequestEndsTheRestoringAndSaysSo)
{
  for (const char *name : {"a.txt", "b.txt", "c.txt"})
    tu::write_text_file(source_dir_ / name, name, seconds(3600));
  ASSERT_EQ(tu::run_sync(encrypted_tree()), 3u);
  std::stop_source stop;

  const TreeRestoreResult result = restore_tree::run(
      target_dir_.wstring(), back_dir_, false, stop.get_token(),
      [&](const std::wstring &) { stop.request_stop(); });

  EXPECT_TRUE(result.stopped);
  EXPECT_FALSE(result.complete());
  EXPECT_EQ(result.decrypted, 1u)
      << "the file in hand is finished, the next one is not begun";
}

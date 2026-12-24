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
#include "ScopedDeleteMode.h"
#include "ScopedRecycleBin.h"
#include "SyncRunner.h"
#include "TestPaths.h"
#include <atomic>
#include <stop_token>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <tuple>
#include <vector>
#ifdef _UNIX
#include <unistd.h>
#endif
import afs_core.age;
import afs_core.config;
import afs_core.copy_log;
import afs_core.encryption_key;
import afs_core.restore;
import afs_core.synchronize;
import afs_core.target_encryption;
import utilities.file_time;
import utilities.translation;

using namespace AFS_Core;

namespace {

namespace fs = std::filesystem;
using std::string;
using std::chrono::seconds;

class TargetEncryptionTest
    : public ::testing::
          Test { // [TargetEncryptionTests.md#TargetEncryptionTest]
protected:
  const fs::path root_ =
      fs::path(TestPaths::scratch_dir()) / "target_encryption";
  const fs::path source_dir_ = root_ / "source";
  const fs::path target_dir_ = root_ / "target";
  const tu::ScopedRecycleBin bin_; // [TargetEncryptionTests.md#bin-of-its-own]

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
    Synchronize::destroy();
    Config::instance().reset();
    fs::remove(encryption_key::identity_file());
    std::error_code ec;
    fs::remove_all(root_, ec);
  }
  SyncItem encrypted_dir() const
  {
    SyncItem si;
    si.name(L"verschluesselt");
    si.sync_cycle(0);
    si.sync_item_type(SyncItemType::Dir);
    si.source(source_dir_.wstring());
    si.target(target_dir_.wstring());
    si.encrypt_target(true);
    return si;
  }
  SyncReport report_of_a_pass(
      const SyncItem &si,
      std::size_t &copies) const // [TargetEncryptionTests.md#report_of_a_pass]
  {
    SyncReport report;
    const SyncReportGuard guard(&report);
    copies = tu::run_sync(si);
    return report;
  }
  bool target_is_empty() const { return fs::is_empty(target_dir_); }
  static string read(const fs::path &file)
  {
    return (std::ostringstream()
            << std::ifstream(file, std::ios::binary).rdbuf())
        .str();
  }
  static string
  opened(const fs::path &file) // [TargetEncryptionTests.md#opened]
  {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream out;
    EXPECT_EQ(age::decrypt(in, out, *encryption_key::identity()),
              age::Result::OK)
        << file;
    return out.str();
  }
};

} // namespace

TEST_F(
    TargetEncryptionTest,
    AKeyThatCannotBeSavedIsNotTakenIntoUse) // [TargetEncryptionTests.md#key-not-saved]
{
  Config::instance().reset();
  fs::remove(encryption_key::identity_file());
  fs::create_directory(encryption_key::identity_file());

  EXPECT_FALSE(encryption_key::create());

  EXPECT_FALSE(encryption_key::recipient().has_value())
      << "files would be encrypted for a key nobody has";
  EXPECT_FALSE(encryption_key::identity().has_value());
  fs::remove(encryption_key::identity_file());
}

TEST_F(
    TargetEncryptionTest,
    TheKeyIsMadeOnceAndKeptInAFileTheAgeToolReads) // [TargetEncryptionTests.md#key]
{
  const std::optional<string> identity = encryption_key::identity();
  ASSERT_TRUE(identity.has_value());
  EXPECT_EQ(encryption_key::recipient(), age::recipient_of(*identity));
  EXPECT_EQ(Config::instance().settings().encryption_recipient(),
            *encryption_key::recipient());
  const string text = read(encryption_key::identity_file());
  EXPECT_NE(text.find("# public key: " + *encryption_key::recipient() + "\n"),
            string::npos)
      << text;
  EXPECT_TRUE(text.ends_with(*identity + "\n"));
#ifndef _WIN32
  EXPECT_EQ(fs::status(encryption_key::identity_file()).permissions() &
                (fs::perms::group_all | fs::perms::others_all),
            fs::perms::none);
#endif

  EXPECT_FALSE(encryption_key::create())
      << "a second key would lock out every file encrypted so far";
  EXPECT_EQ(encryption_key::identity(), identity);
}

TEST_F(
    TargetEncryptionTest,
    AKeyFromAnotherComputerIsAdoptedAndAMistypedOneIsNot) // [TargetEncryptionTests.md#adopt]
{
  const string mine = *encryption_key::identity();
  const string other = *age::generate_identity();
  string lower = other;
  std::ranges::transform(lower, lower.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });

  EXPECT_FALSE(encryption_key::adopt(other.substr(0, 40)));
  EXPECT_FALSE(encryption_key::adopt("age1keinschluessel"));
  EXPECT_EQ(encryption_key::identity(), mine)
      << "a refused key changes nothing";
  EXPECT_TRUE(encryption_key::adopt("  " + lower + " \r"));

  EXPECT_EQ(encryption_key::identity(), other);
  EXPECT_EQ(encryption_key::recipient(), age::recipient_of(other));
}

TEST_F(
    TargetEncryptionTest,
    AnAdoptedKeyDoesNotLockOutTheFilesOfTheEarlierOne) // [TargetEncryptionTests.md#earlier-keys]
{
  const string first = *encryption_key::identity();
  tu::write_text_file(source_dir_ / "alt.txt", "unter dem ersten Schluessel");
  ASSERT_EQ(target_encryption::encrypt_file(source_dir_ / "alt.txt",
                                            target_dir_ / "alt.age"),
            age::Result::OK);
  const string second = *age::generate_identity();

  ASSERT_TRUE(encryption_key::adopt(second));
  tu::write_text_file(source_dir_ / "neu.txt", "unter dem zweiten");
  ASSERT_EQ(target_encryption::encrypt_file(source_dir_ / "neu.txt",
                                            target_dir_ / "neu.age"),
            age::Result::OK);

  EXPECT_EQ(encryption_key::identities(), (std::vector<string>{second, first}));
  EXPECT_EQ(target_encryption::decrypt_file(target_dir_ / "alt.age",
                                            root_ / "alt.txt"),
            age::Result::OK);
  EXPECT_EQ(read(root_ / "alt.txt"), "unter dem ersten Schluessel");
  EXPECT_EQ(target_encryption::decrypt_file(target_dir_ / "neu.age",
                                            root_ / "neu.txt"),
            age::Result::OK);
  EXPECT_EQ(target_encryption::holds(target_dir_ / "alt.age",
                                     source_dir_ / "alt.txt"),
            true);
  ASSERT_TRUE(encryption_key::adopt(second));
  EXPECT_EQ(encryption_key::identities().size(), 2u)
      << "adopting the same key again adds nothing";
}

TEST_F(TargetEncryptionTest, AFileThatCannotBeOpenedLeavesAnExistingFileAlone)
{
  tu::write_text_file(root_ / "schon-da.txt", "bleibt");
  tu::write_text_file(source_dir_ / "a.txt", "eins");
  ASSERT_EQ(target_encryption::encrypt_file(source_dir_ / "a.txt",
                                            target_dir_ / "a.age"),
            age::Result::OK);
  fs::remove(encryption_key::identity_file());

  EXPECT_EQ(target_encryption::decrypt_file(target_dir_ / "a.age",
                                            root_ / "schon-da.txt"),
            age::Result::WrongKey);

  EXPECT_EQ(read(root_ / "schon-da.txt"), "bleibt");
}

TEST_F(
    TargetEncryptionTest,
    TheTargetHoldsAgeFilesWithTheTimeOfTheSourceAndASecondPassCopiesNothing) // [TargetEncryptionTests.md#pass]
{
  tu::write_text_file(source_dir_ / "brief.txt", "streng geheim",
                      seconds(3600));
  tu::write_text_file(source_dir_ / "leer.txt", "", seconds(3600));
  SyncItem si = encrypted_dir();
  si.sync_empty_files(true);

  EXPECT_EQ(tu::run_sync(si), 2u);

  EXPECT_TRUE(target_encryption::encrypted_file(target_dir_ / "brief.txt"));
  EXPECT_EQ(read(target_dir_ / "brief.txt").find("geheim"), string::npos);
  EXPECT_EQ(fs::file_size(target_dir_ / "brief.txt"), age::encrypted_size(13));
  EXPECT_EQ(opened(target_dir_ / "brief.txt"), "streng geheim");
  EXPECT_EQ(opened(target_dir_ / "leer.txt"), "");
  EXPECT_TRUE(file_time::equal(fs::last_write_time(target_dir_ / "brief.txt"),
                               fs::last_write_time(source_dir_ / "brief.txt")));
  EXPECT_EQ(tu::run_sync(si), 0u)
      << "an encrypted target that is up to date is left alone";
}

TEST_F(
    TargetEncryptionTest,
    EveryComparisonCriterionLeavesAnUpToDateTargetAlone) // [TargetEncryptionTests.md#criteria]
{
  tu::write_text_file(source_dir_ / "brief.txt", "streng geheim",
                      seconds(3600));
  SyncItem si = encrypted_dir();
  ASSERT_EQ(tu::run_sync(si), 1u);
  for (const auto &[time, size, content] :
       {std::tuple{true, false, false}, std::tuple{false, true, false},
        std::tuple{false, false, true}, std::tuple{true, true, true}}) {
    CompareItems criteria;
    criteria.time(time);
    criteria.size(size);
    criteria.content(content);
    si.compare_items(criteria);
    EXPECT_EQ(tu::run_sync(si), 0u) << time << size << content;
  }
}

TEST_F(
    TargetEncryptionTest,
    APlainFileLeftInTheTargetIsReplacedByAnEncryptedOne) // [TargetEncryptionTests.md#plain-leftover]
{
  tu::write_text_file(source_dir_ / "brief.txt", "streng geheim",
                      seconds(3600));
  fs::copy_file(source_dir_ / "brief.txt", target_dir_ / "brief.txt");
  fs::last_write_time(target_dir_ / "brief.txt",
                      fs::last_write_time(source_dir_ / "brief.txt"));

  EXPECT_EQ(tu::run_sync(encrypted_dir()), 1u)
      << "same size, same time, same content - and still not encrypted";

  EXPECT_EQ(opened(target_dir_ / "brief.txt"), "streng geheim");
}

TEST_F(
    TargetEncryptionTest,
    SwitchingTheOptionOffPutsPlainFilesBackIntoTheTarget) // [TargetEncryptionTests.md#switched-off]
{
  tu::write_text_file(source_dir_ / "brief.txt", "streng geheim",
                      seconds(3600));
  SyncItem si = encrypted_dir();
  ASSERT_EQ(tu::run_sync(si), 1u);
  si.encrypt_target(false);
  for (const auto &[time, size, content] :
       {std::tuple{true, false, false}, std::tuple{false, true, false},
        std::tuple{false, false, true}}) {
    CompareItems criteria;
    criteria.time(time);
    criteria.size(size);
    criteria.content(content);
    si.compare_items(criteria);
    ASSERT_EQ(target_encryption::encrypt_file(source_dir_ / "brief.txt",
                                              target_dir_ / "brief.txt"),
              age::Result::OK);
    fs::last_write_time(target_dir_ / "brief.txt",
                        fs::last_write_time(source_dir_ / "brief.txt"));

    EXPECT_EQ(tu::run_sync(si), 1u) << time << size << content;

    EXPECT_EQ(read(target_dir_ / "brief.txt"), "streng geheim")
        << time << size << content;
    EXPECT_EQ(tu::run_sync(si), 0u) << time << size << content;
  }
}

TEST_F(
    TargetEncryptionTest,
    ALargerTargetFileThatIsNoEncryptedCopyIsNotReplaced) // [TargetEncryptionTests.md#switched-off]
{
  tu::write_text_file(source_dir_ / "brief.txt", "streng geheim",
                      seconds(3600));
  const std::string edited(age::encrypted_size(13), 'x');
  tu::write_text_file(target_dir_ / "brief.txt", edited, seconds(3600));
  SyncItem si = encrypted_dir();
  si.encrypt_target(false);
  CompareItems by_size;
  by_size.content(false);
  by_size.size(true);
  si.compare_items(by_size);

  EXPECT_EQ(tu::run_sync(si), 0u)
      << "the same size as an encrypted copy, but not one";

  EXPECT_EQ(read(target_dir_ / "brief.txt"), edited);
}

TEST_F(
    TargetEncryptionTest,
    AChangedSourceIsEncryptedAgainAndTheEarlierVersionComesBackReadable) // [TargetEncryptionTests.md#version]
{
  tu::write_text_file(source_dir_ / "brief.txt", "erste Fassung",
                      seconds(3600));
  SyncItem si = encrypted_dir();
  si.father_son_principle(true);
  ASSERT_EQ(tu::run_sync(si), 1u);
  tu::write_text_file(source_dir_ / "brief.txt", "zweite Fassung, laenger");
  ASSERT_EQ(tu::run_sync(si), 1u);
  EXPECT_EQ(opened(target_dir_ / "brief.txt"), "zweite Fassung, laenger");
  EXPECT_EQ(opened(target_dir_ / "brief.txt.bak.1"), "erste Fassung");
  const std::stop_token stop;

  const Restorables found = restore::find({si}, stop);
  ASSERT_EQ(found.size(), 1u);
  const std::optional<fs::path> back =
      restore::put_back(found[0], root_ / "zurueck");

  ASSERT_TRUE(back.has_value());
  EXPECT_EQ(read(*back), "erste Fassung")
      << "an earlier version is handed back decrypted";
  EXPECT_TRUE(fs::exists(target_dir_ / "brief.txt.bak.1"))
      << "and stays in the target";
}

TEST_F(
    TargetEncryptionTest,
    AFileDeletedFromTheTargetComesBackFromTheBinReadable) // [TargetEncryptionTests.md#bin]
{
  const tu::ScopedDeleteMode to_bin(DeleteMode::RecycleBin);
  tu::write_text_file(source_dir_ / "brief.txt", "streng geheim",
                      seconds(3600));
  SyncItem si = encrypted_dir();
  si.delete_in_target(true);
  ASSERT_EQ(tu::run_sync(si), 1u);
  fs::remove(source_dir_ / "brief.txt");
  tu::run_sync(si);
  ASSERT_FALSE(fs::exists(target_dir_ / "brief.txt"));
  const std::stop_token stop;

  const Restorables found = restore::find({si}, stop);
  ASSERT_EQ(found.size(), 1u);
  const std::optional<fs::path> back =
      restore::put_back(found[0], root_ / "zurueck");

  ASSERT_TRUE(back.has_value());
  EXPECT_EQ(read(*back), "streng geheim");
  EXPECT_TRUE(RecycleBin::instance().list_items().empty())
      << "the file left the bin";
}

TEST_F(
    TargetEncryptionTest,
    AnAgeFileOfTheUserIsRestoredAsItIs) // [TargetEncryptionTests.md#foreign-age-file]
{
  const string foreign_identity = *age::generate_identity();
  std::istringstream plain("gehoert jemand anderem");
  std::ostringstream box;
  ASSERT_EQ(age::encrypt(plain, box, *age::recipient_of(foreign_identity)),
            age::Result::OK);
  tu::write_text_file(target_dir_ / "fremd.age.bak.1", box.str());
  SyncItem si = encrypted_dir();
  si.father_son_principle(true);
  const std::stop_token stop;

  const Restorables found = restore::find({si}, stop);
  ASSERT_EQ(found.size(), 1u);
  const std::optional<fs::path> back =
      restore::put_back(found[0], root_ / "zurueck");

  ASSERT_TRUE(back.has_value());
  EXPECT_EQ(read(*back), box.str());
}

TEST_F(
    TargetEncryptionTest,
    WithoutTheSecretKeyFilesAreStillEncryptedAndTheSizeIsChecked) // [TargetEncryptionTests.md#recipient-only]
{
  const string identity = *encryption_key::identity();
  fs::remove(encryption_key::identity_file());
  tu::write_text_file(source_dir_ / "brief.txt", "streng geheim",
                      seconds(3600));

  EXPECT_EQ(tu::run_sync(encrypted_dir()), 1u);

  EXPECT_FALSE(target_encryption::holds(target_dir_ / "brief.txt",
                                        source_dir_ / "brief.txt")
                   .has_value())
      << "nothing can be said without the key";
  EXPECT_EQ(target_encryption::decrypt_file(target_dir_ / "brief.txt",
                                            root_ / "offen.txt"),
            age::Result::WrongKey);
  EXPECT_FALSE(fs::exists(root_ / "offen.txt"));
  ASSERT_TRUE(encryption_key::adopt(identity));
  EXPECT_EQ(opened(target_dir_ / "brief.txt"), "streng geheim");
}

TEST_F(TargetEncryptionTest, HoldsTellsWhetherTheEncryptedFileIsThePlainOne)
{
  tu::write_text_file(source_dir_ / "a.txt", "eins zwei drei");
  tu::write_text_file(source_dir_ / "anders.txt", "eins zwei vier");
  tu::write_text_file(source_dir_ / "kuerzer.txt", "eins zwei");
  tu::write_text_file(source_dir_ / "laenger.txt", "eins zwei drei vier");
  ASSERT_EQ(target_encryption::encrypt_file(source_dir_ / "a.txt",
                                            target_dir_ / "a.age"),
            age::Result::OK);

  EXPECT_EQ(
      target_encryption::holds(target_dir_ / "a.age", source_dir_ / "a.txt"),
      true);
  EXPECT_EQ(target_encryption::holds(target_dir_ / "a.age",
                                     source_dir_ / "anders.txt"),
            false);
  EXPECT_EQ(target_encryption::holds(target_dir_ / "a.age",
                                     source_dir_ / "kuerzer.txt"),
            false);
  EXPECT_EQ(target_encryption::holds(target_dir_ / "a.age",
                                     source_dir_ / "laenger.txt"),
            false);
  EXPECT_EQ(
      target_encryption::holds(source_dir_ / "a.txt", source_dir_ / "a.txt"),
      false)
      << "a plain file is not an encrypted copy";
}

TEST_F(TargetEncryptionTest, ADamagedFileIsNotHandedOutHalfDecrypted)
{
  tu::write_text_file(source_dir_ / "gross.bin",
                      string(3 * age::CHUNK_BYTES, 'x'));
  ASSERT_EQ(target_encryption::encrypt_file(source_dir_ / "gross.bin",
                                            target_dir_ / "gross.age"),
            age::Result::OK);
  fs::resize_file(target_dir_ / "gross.age",
                  fs::file_size(target_dir_ / "gross.age") - 5);

  EXPECT_EQ(target_encryption::decrypt_file(target_dir_ / "gross.age",
                                            root_ / "offen.bin"),
            age::Result::Damaged);

  EXPECT_FALSE(fs::exists(root_ / "offen.bin"))
      << "two whole chunks were written before the damage showed";
}

TEST_F(
    TargetEncryptionTest,
    WhatCannotBeEncryptedIsRefusedWithItsReason) // [TargetEncryptionTests.md#refusal]
{
  SyncItem plain = encrypted_dir();
  plain.encrypt_target(false);
  plain.two_way_sync(true);
  SyncItem two_way = encrypted_dir();
  two_way.two_way_sync(true);
  SyncItem moves = encrypted_dir();
  moves.track_moves(true);

  EXPECT_FALSE(target_encryption::refusal(plain).has_value());
  EXPECT_FALSE(target_encryption::refusal(encrypted_dir()).has_value());
  EXPECT_EQ(target_encryption::refusal(two_way),
            translation::translate("encryption_not_with_two_way"));
  EXPECT_EQ(target_encryption::refusal(moves),
            translation::translate("encryption_not_with_track_moves"));
  Config::instance().settings().encryption_recipient("");
  EXPECT_EQ(target_encryption::refusal(encrypted_dir()),
            translation::translate("encryption_key_missing"));
}

TEST_F(
    TargetEncryptionTest,
    APassWithoutAKeyCopiesNothingAndSaysWhy) // [TargetEncryptionTests.md#pass-refused]
{
  tu::write_text_file(source_dir_ / "brief.txt", "streng geheim",
                      seconds(3600));
  Config::instance().add(encrypted_dir());
  Config::instance().settings().encryption_recipient("");

  Synchronize::create(SyncType::Single);
  for (int i = 0; i < 500 && !Config::instance().syncitems()[0].last_run(); ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  Synchronize::destroy();

  EXPECT_FALSE(fs::exists(target_dir_ / "brief.txt"))
      << "never as a plain file instead";
  ASSERT_TRUE(Config::instance().syncitems()[0].last_run().has_value());
  EXPECT_EQ(Config::instance().syncitems()[0].last_run()->errors, 1u);
  EXPECT_NE(Config::instance().syncitems()[0].last_run()->first_error.find(
                translation::translate("encryption_key_missing")),
            std::wstring::npos);
}

TEST_F(TargetEncryptionTest, TheOptionAndTheRecipientSurviveSavingAndLoading)
{
  const fs::path file = root_ / "autofilesync.json";
  const string recipient = *encryption_key::recipient();
  Config::instance().add(encrypted_dir());
  ASSERT_TRUE(Config::instance().write(file.wstring()));

  Config::instance().reset();
  ASSERT_TRUE(Config::instance().read(file.wstring()));

  ASSERT_EQ(Config::instance().syncitems().size(), 1u);
  EXPECT_TRUE(Config::instance().syncitems()[0].encrypt_target());
  EXPECT_EQ(encryption_key::recipient(), recipient);
  EXPECT_EQ(read(file).find("AGE-SECRET-KEY"), string::npos)
      << "the secret key is not part of the configuration";
}

TEST_F(
    TargetEncryptionTest,
    WhatKeepsAFileFromBeingEncryptedIsToldApart) // [TargetEncryptionTests.md#encrypt-failures]
{
  tu::write_text_file(source_dir_ / "a.txt", "eins");
  const age::Progress stop_at_once = [](uint64_t) { return false; };

  EXPECT_EQ(target_encryption::encrypt_file(source_dir_ / "fehlt.txt",
                                            target_dir_ / "fehlt.age"),
            age::Result::ReadFailed);
  EXPECT_TRUE(target_is_empty()) << "no file for a source that was not read";
  EXPECT_EQ(target_encryption::encrypt_file(
                source_dir_ / "a.txt", target_dir_ / "kein-ordner" / "a.age"),
            age::Result::WriteFailed);
  EXPECT_EQ(target_encryption::encrypt_file(
                source_dir_ / "a.txt", target_dir_ / "a.age", stop_at_once),
            age::Result::Stopped);
  Config::instance().settings().encryption_recipient("");
  EXPECT_EQ(target_encryption::encrypt_file(source_dir_ / "a.txt",
                                            target_dir_ / "ohne.age"),
            age::Result::CryptoFailed);
  EXPECT_FALSE(fs::exists(target_dir_ / "ohne.age"))
      << "without a key nothing is written, in particular no plain file";
}

TEST_F(
    TargetEncryptionTest,
    WhatKeepsAFileFromBeingDecryptedIsToldApartAndLeavesNoFile) // [TargetEncryptionTests.md#decrypt-failures]
{
  tu::write_text_file(source_dir_ / "a.txt", "eins");
  ASSERT_EQ(target_encryption::encrypt_file(source_dir_ / "a.txt",
                                            target_dir_ / "a.age"),
            age::Result::OK);
  const fs::path plain = root_ / "offen.txt";
  const age::Progress stop_at_once = [](uint64_t) { return false; };

  EXPECT_EQ(target_encryption::decrypt_file(target_dir_ / "fehlt.age", plain),
            age::Result::ReadFailed);
  EXPECT_FALSE(fs::exists(plain));
  EXPECT_EQ(target_encryption::decrypt_file(target_dir_ / "a.age",
                                            root_ / "kein-ordner" / "a.txt"),
            age::Result::WriteFailed);
  EXPECT_EQ(target_encryption::decrypt_file(source_dir_ / "a.txt", plain),
            age::Result::NotEncrypted);
  EXPECT_FALSE(fs::exists(plain));
  EXPECT_EQ(target_encryption::decrypt_file(target_dir_ / "a.age", plain,
                                            stop_at_once),
            age::Result::Stopped);
  EXPECT_FALSE(fs::exists(plain)) << "a stopped decryption leaves no half file";
}

TEST_F(TargetEncryptionTest, NothingCanBeSaidAboutAFileThatIsNotThere)
{
  tu::write_text_file(source_dir_ / "a.txt", "eins");
  ASSERT_EQ(target_encryption::encrypt_file(source_dir_ / "a.txt",
                                            target_dir_ / "a.age"),
            age::Result::OK);

  EXPECT_FALSE(
      target_encryption::holds(target_dir_ / "fehlt.age", source_dir_ / "a.txt")
          .has_value());
  EXPECT_FALSE(
      target_encryption::holds(target_dir_ / "a.age", source_dir_ / "fehlt.txt")
          .has_value());
  EXPECT_FALSE(target_encryption::encrypted_file(target_dir_ / "fehlt.age"));
}

TEST_F(TargetEncryptionTest,
       EveryFailureHasAMessageOfItsOwn) // [TargetEncryptionTests.md#messages]
{
  const std::vector<age::Result> failures = {
      age::Result::Stopped,     age::Result::ReadFailed,
      age::Result::WriteFailed, age::Result::NotEncrypted,
      age::Result::WrongKey,    age::Result::Damaged,
      age::Result::CryptoFailed};
  std::set<std::wstring> messages;

  for (const age::Result failure : failures) {
    EXPECT_FALSE(target_encryption::message(failure).empty());
    messages.insert(target_encryption::message(failure));
  }

  EXPECT_EQ(messages.size(), failures.size());
  EXPECT_TRUE(target_encryption::message(age::Result::OK).empty());
}

TEST_F(
    TargetEncryptionTest,
    ASourceOnAnotherComputerIsRefused) // [TargetEncryptionTests.md#remote-source]
{
  SshAccount account;
  account.set_name("nas");
  account.set_user("anna");
  account.set_host("192.0.2.1");
  Config::instance().add(account);
  SyncItem remote = encrypted_dir();
  remote.source(L"nas:/home/anna/briefe");

  ASSERT_TRUE(remote.ssh_source());
  EXPECT_EQ(target_encryption::refusal(remote),
            translation::translate("encryption_needs_local_source"));
}

TEST_F(
    TargetEncryptionTest,
    StoppingWhileAFileIsEncryptedLeavesNoHalfFile) // [TargetEncryptionTests.md#stopped-pass]
{
  constexpr std::size_t LARGE_FILE_BYTES = 64u << 20;
  tu::write_large_file(source_dir_ / "gross.bin", LARGE_FILE_BYTES);
  std::jthread stopper([this](const std::stop_token &pass_over) {
    while (target_is_empty() && !pass_over.stop_requested())
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    Synchronize::stop();
  });
  std::size_t copies = 0;

  const SyncReport report = report_of_a_pass(encrypted_dir(), copies);

  stopper.request_stop();
  stopper.join();
  Synchronize::start(); // [TargetEncryptionTests.md#stopped-pass]
  ASSERT_EQ(copies, 0u) << "the file was encrypted before the stop arrived - "
                           "it must be larger";
  EXPECT_TRUE(target_is_empty());
  EXPECT_TRUE(report.successful()) << "a stop is not an error";
}

TEST_F(
    TargetEncryptionTest,
    TheSyncClassesWriteNoPlainFileWhenTheKeyIsGone) // [TargetEncryptionTests.md#key-gone]
{
  tu::write_text_file(source_dir_ / "brief.txt", "streng geheim");
  Config::instance().settings().encryption_recipient("");
  std::size_t copies = 0;

  const SyncReport report = report_of_a_pass(encrypted_dir(), copies);

  EXPECT_EQ(copies, 0u);
  EXPECT_TRUE(target_is_empty());
  ASSERT_EQ(report.errors().size(), 1u);
  EXPECT_NE(
      report.errors().front().find(translation::translate("encryption_failed")),
      std::wstring::npos)
      << report.errors().front();
}

#ifdef _UNIX
TEST_F(
    TargetEncryptionTest,
    ASourceThatCannotBeReadIsReportedAndTheNextFileIsEncrypted) // [TargetEncryptionTests.md#unreadable-source]
{
  if (geteuid() == 0)
    GTEST_SKIP() << "root is refused nothing";
  tu::write_text_file(source_dir_ / "a-gesperrt.txt", "geheim");
  tu::write_text_file(source_dir_ / "b-offen.txt", "auch geheim");
  fs::permissions(source_dir_ / "a-gesperrt.txt", fs::perms::none);
  std::size_t copies = 0;

  const SyncReport report = report_of_a_pass(encrypted_dir(), copies);

  fs::permissions(source_dir_ / "a-gesperrt.txt", fs::perms::owner_all);
  EXPECT_EQ(copies, 1u);
  ASSERT_EQ(report.errors().size(), 1u);
  EXPECT_NE(report.errors().front().find(L"a-gesperrt.txt"), std::wstring::npos)
      << report.errors().front();
  EXPECT_FALSE(fs::exists(target_dir_ / "a-gesperrt.txt"));
  EXPECT_EQ(opened(target_dir_ / "b-offen.txt"), "auch geheim");
}

TEST_F(
    TargetEncryptionTest,
    ATargetThatCannotBeWrittenIsReported) // [TargetEncryptionTests.md#unwritable-target]
{
  if (geteuid() == 0)
    GTEST_SKIP() << "root is refused nothing";
  tu::write_text_file(source_dir_ / "brief.txt", "streng geheim");
  fs::permissions(target_dir_, fs::perms::owner_read | fs::perms::owner_exec);
  std::size_t copies = 0;

  const SyncReport report = report_of_a_pass(encrypted_dir(), copies);

  fs::permissions(target_dir_, fs::perms::owner_all);
  EXPECT_EQ(copies, 0u);
  EXPECT_FALSE(report.successful());
  EXPECT_TRUE(target_is_empty());
}
#endif

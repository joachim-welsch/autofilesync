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
#include "FileUtil.h"
#include "ScopedDeleteMode.h"
#include "ScopedLog.h"
#include "ScopedRecycleBin.h"
#include "TestPaths.h"
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>
import afs_core.bin_cleanup;
import afs_core.config;
import afs_core.restore;
import utilities.file_name;
import utilities.str_util;
import utilities.translation;

using namespace AFS_Core;

namespace {

namespace fs = std::filesystem;
using std::chrono::days;
using std::chrono::hours;
using std::chrono::system_clock;

class BinCleanupTest
    : public ::testing::Test { // [BinCleanupTests.md#BinCleanupTest]
protected:
  tu::ScopedRecycleBin bin_;
  const system_clock::time_point now_ = system_clock::now();

  fs::path
  deleted(const fs::path &origin,
          system_clock::duration ago) const // [BinCleanupTests.md#deleted]
  {
    const fs::path item = file_name::with_timestamp_prefix(origin, now_ - ago);
    tu::write_text_file(bin_.path() / item, "inhalt");
    return item;
  }
  bool in_bin(const fs::path &item) const
  {
    return fs::exists(bin_.path() / item);
  }
};

class BinCleanupPassTest
    : public BinCleanupTest { // [BinCleanupTests.md#BinCleanupPassTest]
protected:
  const tu::ScopedDeleteMode delete_mode_{DeleteMode::RecycleBin};
  const uint16_t previous_days_ =
      Config::instance().settings().recycle_bin_days();
  const tu::ScopedLog log_{fs::temp_directory_path() /
                           ("autofilesync_bin_cleanup_" +
                            std::to_string(TestPaths::process_id()) + ".log")};

  void TearDown() override
  {
    Config::instance().settings().recycle_bin_days(previous_days_);
  }
  static void keep_for(uint16_t days)
  {
    Config::instance().settings().recycle_bin_days(days);
  }
  int logged_removals(std::size_t files, uint16_t days) const
  {
    const std::string message = util::wstring_to_string(
        translation::translate("recycle_bin_expired", {std::to_wstring(files),
                                                       std::to_wstring(days)}));
    std::ifstream in(log_.path());
    int count = 0;
    for (std::string line; std::getline(in, line);)
      if (line.find(message) != std::string::npos)
        ++count;
    return count;
  }
};

} // namespace

TEST_F(BinCleanupTest, TheTimeOfDeletionIsReadFromTheNameInTheBin)
{
  const fs::path item = deleted("home/anna/brief.txt", days(3));

  const std::optional<system_clock::time_point> time =
      restore::deleted_at(item);

  ASSERT_TRUE(time.has_value());
  EXPECT_LT(std::chrono::abs(*time - (now_ - days(3))),
            std::chrono::seconds(1));
  EXPECT_FALSE(restore::deleted_at("home/anna/ohne-stempel.txt").has_value());
}

TEST_F(BinCleanupTest,
       OnlyFilesOlderThanTheAgeAreRemoved) // [BinCleanupTests.md#age]
{
  const fs::path old = deleted("home/anna/alt.txt", days(31));
  const fs::path border = deleted("home/anna/grenze.txt", days(30) + hours(1));
  const fs::path young = deleted("home/anna/jung.txt", days(29));
  const fs::path today = deleted("home/anna/heute.txt", hours(0));

  EXPECT_EQ(bin_cleanup::remove_older_than(days(30), now_), 2u);

  EXPECT_FALSE(in_bin(old));
  EXPECT_FALSE(in_bin(border));
  EXPECT_TRUE(in_bin(young));
  EXPECT_TRUE(in_bin(today));
}

TEST_F(BinCleanupTest,
       AFileWithoutATimeOfDeletionStays) // [BinCleanupTests.md#unstamped]
{
  tu::write_text_file(bin_.path() / "home" / "anna" / "von-hand.txt",
                      "selbst hineingelegt");
  deleted("home/anna/alt.txt", days(400));

  EXPECT_EQ(bin_cleanup::remove_older_than(days(1), now_), 1u);

  EXPECT_TRUE(in_bin("home/anna/von-hand.txt"));
}

TEST_F(
    BinCleanupTest,
    DirectoriesThatBecomeEmptyGoAndTheBinStays) // [BinCleanupTests.md#empty-directories]
{
  deleted("home/anna/briefe/2019/alt.txt", days(90));
  const fs::path young = deleted("home/anna/jung.txt", days(1));

  EXPECT_EQ(bin_cleanup::remove_older_than(days(30), now_), 1u);

  EXPECT_FALSE(in_bin("home/anna/briefe"));
  EXPECT_TRUE(in_bin(young));
  EXPECT_EQ(bin_cleanup::remove_older_than(days(0), now_), 1u);
  EXPECT_TRUE(fs::exists(bin_.path())) << "the bin itself is not removed";
  EXPECT_TRUE(fs::is_empty(bin_.path()));
}

TEST_F(
    BinCleanupTest,
    ADeletedDirectoryGoesWithTheAgeOfItsDeletion) // [BinCleanupTests.md#stamped-directory]
{
  const fs::path directory =
      file_name::with_timestamp_prefix("home/anna/projekt", now_ - days(60));
  tu::write_text_file(bin_.path() / directory / "a.txt", "a");
  tu::write_text_file(bin_.path() / directory / "sub" / "b.txt", "b");

  EXPECT_EQ(bin_cleanup::remove_older_than(days(90), now_), 0u);
  EXPECT_EQ(bin_cleanup::remove_older_than(days(30), now_), 2u);

  EXPECT_FALSE(in_bin(directory));
}

TEST_F(
    BinCleanupPassTest,
    APassRemovesNothingWithoutAPeriodOrWithPermanentDeletion) // [BinCleanupTests.md#pass-switched-off]
{
  const fs::path old = deleted("home/anna/alt.txt", days(400));

  keep_for(0);
  bin_cleanup::run_if_due();
  EXPECT_TRUE(in_bin(old)) << "no period is set";
  keep_for(30);
  Config::instance().settings().delete_mode(DeleteMode::Permanent);
  bin_cleanup::run_if_due();

  EXPECT_TRUE(in_bin(old)) << "the bin is not in use and may be an archive";
}

TEST_F(
    BinCleanupPassTest,
    TheFirstPassRemovesWhatIsOverdueAndTheNextOneWaits) // [BinCleanupTests.md#pass-due]
{
  const fs::path old = deleted("home/anna/alt.txt", days(31));
  const fs::path young = deleted("home/anna/jung.txt", days(29));
  keep_for(30);

  bin_cleanup::run_if_due();

  EXPECT_FALSE(in_bin(old));
  EXPECT_TRUE(in_bin(young));
  EXPECT_EQ(logged_removals(1, 30), 1);
  const fs::path later = deleted("home/anna/spaeter.txt", days(90));
  bin_cleanup::run_if_due();
  EXPECT_TRUE(in_bin(later)) << "the bin is listed once per interval only";
  EXPECT_EQ(logged_removals(1, 30), 1);
}

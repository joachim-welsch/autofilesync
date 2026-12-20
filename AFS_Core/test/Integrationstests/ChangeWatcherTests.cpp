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
#include "ScopedLoggingSetup.h"
#include <chrono>
#include <filesystem>
#include <optional>
#include <thread>
#include <vector>
import afs_core.change_watcher;

using namespace AFS_Core;

namespace fs = std::filesystem;
using std::chrono::milliseconds;

namespace {
class ChangeWatcherTest
    : public ::testing::Test { // [ChangeWatcherTests.md#ChangeWatcherTest]
protected:
  const fs::path root_ =
      fs::temp_directory_path() / "autofilesync_changewatcher_test";
  std::optional<tu::ScopedLoggingSetup>
      logging_; // [ChangeWatcherTests.md#log-in-test-dir]
  std::optional<ChangeWatcher> watcher_;
  static constexpr milliseconds QUIET{
      1500}; // [ChangeWatcherTests.md#wait_until_quiet]
  void SetUp() override
  {
    fs::remove_all(root_);
    fs::create_directories(root_ / "tree" / "sub");
    fs::create_directories(root_ / "flat");
    logging_.emplace();
    Logging::instance().set_log_file_path_name((root_ / "test.log").wstring());
  }
  void TearDown() override
  {
    watcher_.reset();
    logging_.reset();
    fs::remove_all(root_);
  }

  ChangeWatcher &
  watch(const std::vector<WatchedDir> &dirs) // [ChangeWatcherTests.md#watch]
  {
    std::this_thread::sleep_for(milliseconds(100));
    return watcher_.emplace(dirs);
  }

  static bool noticed(const ChangeWatcher &watcher, const std::wstring &item,
                      int timeout_ms = 3000) // [ChangeWatcherTests.md#noticed]
  {
    for (int waited = 0; waited < timeout_ms; waited += 20) {
      if (watcher.last_change(item))
        return true;
      std::this_thread::sleep_for(milliseconds(20));
    }
    return false;
  }

  static void wait_until_quiet(
      const ChangeWatcher &watcher,
      const std::wstring &item) // [ChangeWatcherTests.md#wait_until_quiet]
  {
    while (std::chrono::steady_clock::now() -
               watcher.last_change(item).value_or(ChangeWatcher::TimePoint{}) <
           QUIET)
      std::this_thread::sleep_for(milliseconds(20));
  }
};
} // namespace

TEST_F(ChangeWatcherTest, AFileWrittenBelowAWatchedTreeIsNoticed)
{
  ChangeWatcher &watcher = watch({{L"baum", root_ / "tree", true}});
  ASSERT_TRUE(ChangeWatcher::available());
  ASSERT_TRUE(watcher.watching(L"baum"));
  EXPECT_FALSE(watcher.last_change(L"baum").has_value())
      << "nothing happened yet";

  tu::write_text_file(root_ / "tree" / "sub" / "neu.txt", "x");

  EXPECT_TRUE(noticed(watcher, L"baum"));
  wait_until_quiet(watcher, L"baum");
  watcher.clear(L"baum");
  EXPECT_FALSE(watcher.last_change(L"baum").has_value());
}

TEST_F(
    ChangeWatcherTest,
    ADirectoryCreatedLaterIsWatchedToo) // [ChangeWatcherTests.md#ADirectoryCreatedLaterIsWatchedToo]
{
  ChangeWatcher &watcher = watch({{L"baum", root_ / "tree", true}});
  fs::create_directories(root_ / "tree" / "spaeter" / "tief");
  ASSERT_TRUE(noticed(watcher, L"baum"));
  wait_until_quiet(watcher, L"baum");
  watcher.clear(L"baum");

  tu::write_text_file(root_ / "tree" / "spaeter" / "tief" / "datei.txt", "x");

  EXPECT_TRUE(noticed(watcher, L"baum"))
      << "a file in a directory that appeared after the start must be seen";
}

TEST_F(ChangeWatcherTest, AFlatWatchIgnoresSubdirectories)
{
  fs::create_directories(root_ / "flat" / "sub");
  ChangeWatcher &watcher = watch({{L"flach", root_ / "flat", false}});
  tu::write_text_file(root_ / "flat" / "sub" / "tief.txt", "x");
  EXPECT_FALSE(noticed(watcher, L"flach", 1000))
      << "a directory item has no subdirectories";

  tu::write_text_file(root_ / "flat" / "oben.txt", "x");
  EXPECT_TRUE(noticed(watcher, L"flach"));
}

TEST_F(ChangeWatcherTest, DeletionsAndRenamesCountAsChanges)
{
  tu::write_text_file(root_ / "tree" / "a.txt", "x");
  ChangeWatcher &watcher = watch({{L"baum", root_ / "tree", true}});
  fs::rename(root_ / "tree" / "a.txt", root_ / "tree" / "b.txt");
  EXPECT_TRUE(noticed(watcher, L"baum"));
  watcher.clear(L"baum");
  fs::remove(root_ / "tree" / "b.txt");
  EXPECT_TRUE(noticed(watcher, L"baum"));
}

TEST_F(
    ChangeWatcherTest,
    AMissingDirectoryIsNotWatched) // [ChangeWatcherTests.md#AMissingDirectoryIsNotWatched]
{
  ChangeWatcher &watcher = watch({{L"weg", root_ / "gibt-es-nicht", true},
                                  {L"da", root_ / "flat", false}});
  EXPECT_FALSE(watcher.watching(L"weg"));
  EXPECT_TRUE(watcher.watching(L"da"));
  EXPECT_FALSE(watcher.watching(L"unbekannt"));
}

TEST_F(
    ChangeWatcherTest,
    AnOverflowMarksEveryWatchedItemAsChanged) // [ChangeWatcherTests.md#AnOverflowMarksEveryWatchedItemAsChanged]
{
  ChangeWatcher &watcher = watch({{L"baum", root_ / "tree", true},
                                  {L"flach", root_ / "flat", false},
                                  {L"weg", root_ / "gibt-es-nicht", false}});
  ASSERT_FALSE(watcher.last_change(L"baum").has_value());

  watcher.test_report_overflow();

  EXPECT_TRUE(watcher.last_change(L"baum").has_value());
  EXPECT_TRUE(watcher.last_change(L"flach").has_value());
  EXPECT_FALSE(watcher.last_change(L"weg").has_value())
      << "an item that is not watched follows its tick and needs no change";
}

#ifdef __linux__
TEST_F(
    ChangeWatcherTest,
    AWatchedDirectoryThatDisappearsIsNoLongerWatched) // [ChangeWatcherTests.md#AWatchedDirectoryThatDisappearsIsNoLongerWatched]
{
  ChangeWatcher &watcher = watch(
      {{L"flach", root_ / "flat", false}, {L"baum", root_ / "tree", true}});
  ASSERT_TRUE(watcher.watching(L"flach"));

  fs::remove_all(root_ / "flat");
  fs::remove_all(root_ / "tree" / "sub");

  for (int waited = 0; waited < 3000 && watcher.watching(L"flach");
       waited += 20)
    std::this_thread::sleep_for(milliseconds(20));
  EXPECT_FALSE(watcher.watching(L"flach"))
      << "a directory created again under this name would be watched by nobody";
  EXPECT_TRUE(noticed(watcher, L"baum"));
  EXPECT_TRUE(watcher.watching(L"baum"))
      << "a subdirectory that goes is an ordinary change of its tree";
}
#endif

TEST_F(ChangeWatcherTest, TwoItemsAreKeptApart)
{
  ChangeWatcher &watcher = watch(
      {{L"baum", root_ / "tree", true}, {L"flach", root_ / "flat", false}});
  tu::write_text_file(root_ / "flat" / "x.txt", "x");
  EXPECT_TRUE(noticed(watcher, L"flach"));
  EXPECT_FALSE(watcher.last_change(L"baum").has_value())
      << "a change in one item's directory must not mark the other";
}

#ifdef __linux__
TEST_F(
    ChangeWatcherTest,
    AFollowedDirectoryLinkIsWatchedAndAnUnfollowedOneIsNot) // [ChangeWatcherTests.md#followed-links]
{
  fs::create_directories(root_ / "elsewhere" / "deep");
  fs::create_directory_symlink(root_ / "elsewhere", root_ / "tree" / "link");
  fs::create_directory_symlink("..", root_ / "tree" / "sub" / "up");
  ChangeWatcher &following = watch({{L"folgt", root_ / "tree", true, true}});
  ASSERT_TRUE(following.watching(L"folgt"))
      << "the loop link must not keep the watcher from starting";

  tu::write_text_file(root_ / "elsewhere" / "deep" / "neu.txt", "x");

  EXPECT_TRUE(noticed(following, L"folgt"))
      << "a change behind a followed link belongs to the item";
  ChangeWatcher &plain = watch({{L"folgt-nicht", root_ / "tree", true}});

  tu::write_text_file(root_ / "elsewhere" / "deep" / "noch-eine.txt", "x");

  EXPECT_FALSE(noticed(plain, L"folgt-nicht", 600))
      << "without the mode a link is not entered";
}

TEST_F(
    ChangeWatcherTest,
    ADirectoryLinkCreatedLaterIsWatchedWhenLinksAreFollowed) // [ChangeWatcherTests.md#followed-links]
{
  fs::create_directories(root_ / "elsewhere");
  ChangeWatcher &watcher = watch({{L"baum", root_ / "tree", true, true}});
  fs::create_directory_symlink(root_ / "elsewhere", root_ / "tree" / "spaeter");
  ASSERT_TRUE(noticed(watcher, L"baum"));
  wait_until_quiet(watcher, L"baum");
  watcher.clear(L"baum");

  tu::write_text_file(root_ / "elsewhere" / "datei.txt", "x");

  EXPECT_TRUE(noticed(watcher, L"baum"));
}
#endif

#ifdef _UNIX
TEST_F(
    ChangeWatcherTest,
    DirectoriesBehindLinksAreFoundOnceAndLoopsEnd) // [ChangeWatcherTests.md#directories_behind_links]
{
  fs::create_directories(root_ / "elsewhere" / "deep");
  fs::create_directories(root_ / "further");
  fs::create_directory_symlink(root_ / "elsewhere", root_ / "tree" / "one");
  fs::create_directory_symlink(root_ / "elsewhere",
                               root_ / "tree" / "sub" / "two");
  fs::create_directory_symlink(root_ / "further",
                               root_ / "elsewhere" / "deep" / "on");
  fs::create_directory_symlink(root_ / "tree", root_ / "further" / "back");
  fs::create_directory_symlink("sub", root_ / "tree" / "inside");
  fs::create_symlink(root_ / "missing", root_ / "tree" / "dead");

  const std::vector<fs::path> found = directories_behind_links(root_ / "tree");

  EXPECT_EQ(found, (std::vector<fs::path>{fs::canonical(root_ / "elsewhere"),
                                          fs::canonical(root_ / "further")}))
      << "each directory outside the tree once, in the order met; not the link "
         "into the tree itself, not the dead one, and the link back ends the "
         "walk";
}
#endif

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
#include <thread>
#include <string>
#include <vector>
#ifndef _WIN32
#include <unistd.h>
#endif
import afs_core.config;
import afs_core.copy_log;
import afs_core.generations;
import afs_core.synchronize;

using namespace AFS_Core;

namespace {

namespace fs = std::filesystem;
using generations::Names;
using std::wstring;

class GenerationsTest
    : public ::testing::Test { // [GenerationsTests.md#GenerationsTest]
protected:
  const fs::path source_dir_ =
      fs::path(TestPaths::scratch_dir()) / "generations" / "source";
  const fs::path target_dir_ =
      fs::path(TestPaths::scratch_dir()) / "generations" / "target";

  void SetUp() override
  {
    remove_test_dirs();
    fs::create_directories(source_dir_);
    fs::create_directories(target_dir_);
    Synchronize::start();
  }
  void TearDown() override
  {
    Synchronize::destroy();
    Config::instance().reset();
    remove_test_dirs();
  }
  void pile(const fs::path &file,
            int generations) const // [GenerationsTests.md#pile]
  {
    tu::write_text_file(target_dir_ / file, "aktuell");
    tu::write_text_file(source_dir_ / file, "aktuell");
    fs::last_write_time(target_dir_ / file,
                        fs::last_write_time(source_dir_ / file));
    for (int n = 1; n <= generations; ++n)
      tu::write_text_file((target_dir_ / file).string() + ".bak." +
                              std::to_string(n),
                          "Stand " + std::to_string(n));
  }
  bool kept(const std::string &name) const
  {
    return fs::exists(target_dir_ / name);
  }
  void remove_test_dirs() const
  {
    std::error_code ec;
    fs::remove_all(source_dir_.parent_path(), ec);
  }
  SyncItem keeping(uint16_t max_generations) const
  {
    SyncItem si;
    si.sync_cycle(0);
    si.sync_item_type(SyncItemType::Dir);
    si.source(source_dir_.wstring());
    si.target(target_dir_.wstring());
    si.father_son_principle(true);
    si.max_generations(max_generations);
    return si;
  }
  void
  replace(const SyncItem &si,
          const std::string &content) const // [GenerationsTests.md#replace]
  {
    tu::write_text_file(source_dir_ / "daten.txt", content);
    ASSERT_EQ(tu::run_sync(si), 1u) << content;
  }
  std::vector<std::string> target_names() const
  {
    std::vector<std::string> names;
    for (const fs::directory_entry &entry : fs::directory_iterator(target_dir_))
      names.push_back(entry.path().filename().string());
    std::ranges::sort(names);
    return names;
  }
  wstring target(const char *name) const
  {
    return (target_dir_ / name).wstring();
  }
};

} // namespace

TEST(
    GenerationsNameTests,
    OnlyTheFilesOwnNumberedNamesAreGenerations) // [GenerationsTests.md#own-names]
{
  const Names siblings{L"a.txt",
                       L"a.txt.bak.2",
                       L"a.txt.bak.10",
                       L"a.txt.bak.1",
                       L"a.txt.bak",
                       L"a.txt.bak.",
                       L"a.txt.bak.x1",
                       L"a.txt.bak.1x",
                       L"ba.txt.bak.7",
                       L"a.txt.bak.3.bak.9",
                       L"a.txt.bak.99999999999999999999"};

  EXPECT_EQ(generations::numbers(L"/ziel/a.txt", siblings),
            (std::vector<uint64_t>{1, 2, 10}));
  EXPECT_EQ(generations::numbers(L"C:\\ziel\\a.txt", siblings),
            (std::vector<uint64_t>{1, 2, 10}));
  EXPECT_EQ(generations::numbers(L"konto:/ziel/a.txt.bak.3", siblings),
            (std::vector<uint64_t>{9}));
}

TEST(
    GenerationsNameTests,
    TheNextGenerationFollowsTheHighestAndFillsNoGap) // [GenerationsTests.md#next]
{
  EXPECT_EQ(generations::next(L"/ziel/a.txt", Names{}), L"/ziel/a.txt.bak.1");
  EXPECT_EQ(
      generations::next(L"/ziel/a.txt", Names{L"a.txt.bak.1", L"a.txt.bak.2"}),
      L"/ziel/a.txt.bak.3");
  EXPECT_EQ(
      generations::next(L"/ziel/a.txt", Names{L"a.txt.bak.4", L"a.txt.bak.9"}),
      L"/ziel/a.txt.bak.10");
}

TEST(
    GenerationsNameTests,
    TheSurplusAreTheOldestAndNoneWithoutALimit) // [GenerationsTests.md#surplus]
{
  const Names siblings{L"a.txt.bak.3", L"a.txt.bak.4", L"a.txt.bak.11",
                       L"b.txt.bak.1"};

  EXPECT_TRUE(generations::surplus(L"/ziel/a.txt", siblings, 0).empty());
  EXPECT_TRUE(generations::surplus(L"/ziel/a.txt", siblings, 3).empty());
  EXPECT_EQ(generations::surplus(L"/ziel/a.txt", siblings, 2),
            (std::vector<wstring>{L"/ziel/a.txt.bak.3"}));
  EXPECT_EQ(generations::surplus(L"/ziel/a.txt", siblings, 1),
            (std::vector<wstring>{L"/ziel/a.txt.bak.3", L"/ziel/a.txt.bak.4"}));
}

TEST_F(GenerationsTest, WithoutALimitEveryGenerationStays)
{
  const SyncItem si = keeping(0);
  for (const char *content : {"eins", "zwei", "drei", "vier"})
    replace(si, content);

  EXPECT_EQ(target_names(),
            (std::vector<std::string>{"daten.txt", "daten.txt.bak.1",
                                      "daten.txt.bak.2", "daten.txt.bak.3"}));
}

TEST_F(
    GenerationsTest,
    ALimitKeepsTheNewestGenerationsAndTheNumbersGoOn) // [GenerationsTests.md#limit]
{
  const SyncItem si = keeping(2);
  for (const char *content : {"eins", "zwei", "drei", "vier", "fuenf"})
    replace(si, content);

  EXPECT_EQ(target_names(),
            (std::vector<std::string>{"daten.txt", "daten.txt.bak.3",
                                      "daten.txt.bak.4"}));
  EXPECT_EQ(tu::read_text_file(target_dir_ / "daten.txt"), "fuenf");
  EXPECT_EQ(tu::read_text_file(target_dir_ / "daten.txt.bak.4"), "vier");
  EXPECT_EQ(tu::read_text_file(target_dir_ / "daten.txt.bak.3"), "drei");
}

TEST_F(
    GenerationsTest,
    ALimitSetLaterTrimsWhatHasPiledUp) // [GenerationsTests.md#limit-set-later]
{
  for (const char *content : {"eins", "zwei", "drei", "vier"})
    replace(keeping(0), content);

  replace(keeping(1), "fuenf");

  EXPECT_EQ(target_names(),
            (std::vector<std::string>{"daten.txt", "daten.txt.bak.4"}));
  EXPECT_EQ(tu::read_text_file(target_dir_ / "daten.txt.bak.4"), "vier");
}

TEST_F(
    GenerationsTest,
    TheGenerationsOfOtherFilesAreNotCounted) // [GenerationsTests.md#other-files]
{
  tu::write_text_file(target_dir_ / "alt-daten.txt.bak.1", "fremd");
  tu::write_text_file(target_dir_ / "daten.txt.bak.x", "kein Stand");
  const SyncItem si = keeping(1);
  for (const char *content : {"eins", "zwei", "drei"})
    replace(si, content);

  EXPECT_EQ(target_names(),
            (std::vector<std::string>{"alt-daten.txt.bak.1", "daten.txt",
                                      "daten.txt.bak.2", "daten.txt.bak.x"}));
}

TEST_F(
    GenerationsTest,
    AGenerationThatCannotBeRemovedDoesNotKeepTheOthers) // [GenerationsTests.md#not-removable]
{
  for (const char *name : {"a.txt", "a.txt.bak.2", "a.txt.bak.3"})
    tu::write_text_file(target_dir_ / name, name);
  tu::write_text_file(target_dir_ / "a.txt.bak.1" / "inhalt.txt", "bleibt");

  generations::prune(target("a.txt"), false, 1);

  EXPECT_EQ(target_names(),
            (std::vector<std::string>{"a.txt", "a.txt.bak.1", "a.txt.bak.3"}));
  EXPECT_TRUE(kept("a.txt.bak.1/inhalt.txt"));
}

#ifndef _WIN32
TEST_F(
    GenerationsTest,
    AFileThatCannotBeSetAsideIsReportedAndStaysTheCurrentOne) // [GenerationsTests.md#not-set-aside]
{
  if (geteuid() == 0)
    GTEST_SKIP() << "root is refused nothing";
  const SyncItem si = keeping(3);
  replace(si, "erster Stand");
  tu::write_text_file(source_dir_ / "daten.txt", "zweiter Stand, laenger");
  fs::permissions(target_dir_, fs::perms::owner_read | fs::perms::owner_exec);
  SyncReport report;
  {
    SyncReportGuard guard(&report);
    tu::run_sync(si);
  }
  fs::permissions(target_dir_, fs::perms::owner_all);

  EXPECT_FALSE(report.errors().empty());
  EXPECT_EQ(tu::read_text_file(target_dir_ / "daten.txt"), "erster Stand");
  EXPECT_EQ(target_names(), (std::vector<std::string>{"daten.txt"}));
}
#endif

TEST_F(GenerationsTest, PruneRemovesOnlyTheSurplusOfTheNamedFile)
{
  for (const char *name :
       {"a.txt", "a.txt.bak.1", "a.txt.bak.2", "a.txt.bak.3", "b.txt.bak.1"})
    tu::write_text_file(target_dir_ / name, name);

  generations::prune(target("a.txt"), false, 0);
  EXPECT_EQ(target_names().size(), 5u) << "no limit removes nothing";
  generations::prune(target("a.txt"), false, 1);

  EXPECT_EQ(target_names(),
            (std::vector<std::string>{"a.txt", "a.txt.bak.3", "b.txt.bak.1"}));
}

TEST_F(
    GenerationsTest,
    TheWholeTargetIsTrimmedAlsoWhereNoFileChanged) // [GenerationsTests.md#whole-target]
{
  pile("a.txt", 4);
  pile(fs::path("sub") / "tief" / "b.txt", 3);
  SyncItem si = keeping(1);
  si.sync_item_type(SyncItemType::Tree);
  const std::stop_token stop;

  EXPECT_EQ(generations::prune_target(si, stop), 5u);

  EXPECT_TRUE(kept("a.txt.bak.4"));
  EXPECT_FALSE(kept("a.txt.bak.3"));
  EXPECT_TRUE(kept("sub/tief/b.txt.bak.3"));
  EXPECT_FALSE(kept("sub/tief/b.txt.bak.2"));
  EXPECT_EQ(tu::read_text_file(target_dir_ / "a.txt"), "aktuell");
  EXPECT_EQ(generations::prune_target(si, stop), 0u)
      << "nothing is left to trim";
}

TEST_F(GenerationsTest,
       OnlyWhatTheItemSynchronisesIsTrimmed) // [GenerationsTests.md#item-scope]
{
  pile("a.txt", 3);
  pile("b.log", 3);
  pile("geheim.txt", 3);
  pile(fs::path("sub") / "c.txt", 3);
  pile(fs::path("privat") / "d.txt", 3);
  SyncItem dir = keeping(1);
  dir.wildcard(L"*.txt");
  dir.add_exclusion(L"geheim*");
  SyncItem tree = dir;
  tree.sync_item_type(SyncItemType::Tree);
  tree.add_exclusion(L"privat");
  const std::stop_token stop;

  EXPECT_EQ(generations::prune_target(dir, stop), 2u);
  EXPECT_FALSE(kept("a.txt.bak.1"));
  EXPECT_TRUE(kept("b.log.bak.1")) << "the wildcard leaves this file out";
  EXPECT_TRUE(kept("geheim.txt.bak.1")) << "an excluded file";
  EXPECT_TRUE(kept("sub/c.txt.bak.1")) << "a directory item does not go below";

  EXPECT_EQ(generations::prune_target(tree, stop), 2u);
  EXPECT_FALSE(kept("sub/c.txt.bak.1"));
  EXPECT_TRUE(kept("privat/d.txt.bak.1")) << "an excluded directory";
}

TEST_F(
    GenerationsTest,
    NothingIsTrimmedWithoutALimitWithoutThePrincipleOrWhenStopped) // [GenerationsTests.md#not-trimmed]
{
  pile("a.txt", 3);
  SyncItem without_principle = keeping(1);
  without_principle.father_son_principle(false);
  const std::stop_token go;
  std::stop_source stopped;
  stopped.request_stop();
  const std::stop_token stop = stopped.get_token();

  EXPECT_EQ(generations::prune_target(keeping(0), go), 0u);
  EXPECT_EQ(generations::prune_target(without_principle, go), 0u)
      << "a \".bak.1\" is then a file of the user";
  EXPECT_EQ(generations::prune_target(keeping(1), stop), 0u);

  EXPECT_TRUE(kept("a.txt.bak.1"));
}

TEST_F(GenerationsTest,
       AFileItemTrimsOnlyItsOwnFile) // [GenerationsTests.md#file-item]
{
  pile("a.txt", 3);
  pile("b.txt", 3);
  SyncItem si = keeping(1);
  si.sync_item_type(SyncItemType::File);
  si.source((source_dir_ / "a.txt").wstring());
  const std::stop_token stop;

  EXPECT_EQ(generations::prune_target(si, stop), 2u)
      << "target names the directory";
  EXPECT_TRUE(kept("b.txt.bak.1"));
  pile("a.txt", 3);
  si.target((target_dir_ / "a.txt").wstring());
  EXPECT_EQ(generations::prune_target(si, stop), 2u) << "target names the file";
  EXPECT_TRUE(kept("a.txt.bak.3"));
  EXPECT_TRUE(kept("b.txt.bak.1"));
}

TEST_F(GenerationsTest,
       APassTrimsThePilesOfUnchangedFiles) // [GenerationsTests.md#pass]
{
  pile("a.txt", 4);
  SyncItem si = keeping(2);
  si.name(L"mit Grenze");
  Config::instance().add(si);

  Synchronize::create(SyncType::Preview);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  Synchronize::destroy();
  EXPECT_TRUE(kept("a.txt.bak.1")) << "a preview removes nothing";

  Synchronize::create(SyncType::Single);
  for (int i = 0; i < 500 && !Config::instance().syncitems()[0].last_run(); ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  Synchronize::destroy();

  EXPECT_EQ(target_names(),
            (std::vector<std::string>{"a.txt", "a.txt.bak.3", "a.txt.bak.4"}));
}

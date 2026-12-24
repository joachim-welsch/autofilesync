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
#include "ScopedConfigHome.h"
#include "ScopedDeleteMode.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <thread>
import afs_core.config;
import afs_core.item_status;
import afs_core.synchronize;
import utilities.translation;

using namespace AFS_Core;

namespace {

namespace fs = std::filesystem;
using item_status::Time;
using std::wstring;
using std::chrono::hours;
using std::chrono::minutes;
using std::chrono::seconds;
using translation::translate;

const Time NOON{seconds(1'800'000'000)};

class ItemStatusTest
    : public ::testing::Test { // [ItemStatusTests.md#ItemStatusTest]
protected:
  const fs::path root_ =
      fs::temp_directory_path() / "autofilesync_item_status_test";
  const fs::path source_dir_ = root_ / "source";
  const fs::path target_dir_ = root_ / "target";
  const tu::ScopedConfigHome config_home_{
      root_ / "config"}; // [ItemStatusTests.md#config-home]
  std::unique_ptr<tu::ScopedDeleteMode> delete_mode_;

  void SetUp() override
  {
    fs::remove_all(root_);
    fs::create_directories(source_dir_);
    fs::create_directories(target_dir_);
    Config::instance().reset();
    delete_mode_ =
        std::make_unique<tu::ScopedDeleteMode>(DeleteMode::Permanent);
  }
  void TearDown() override
  {
    Synchronize::destroy();
    delete_mode_.reset();
    Config::instance().reset();
    fs::remove_all(item_status::directory());
    fs::remove_all(root_);
  }
  SyncItem tree(const wstring &name = L"Fotos") const
  {
    SyncItem item(name, SyncItemType::Tree, source_dir_.wstring(),
                  target_dir_.wstring(), L"");
    item.sync_cycle(0);
    return item;
  }
  static LastRun failed(std::size_t errors, const wstring &first)
  {
    return {true, errors, first, std::nullopt};
  }
  void run_single_pass() // [ItemStatusTests.md#run_single_pass]
  {
    Synchronize::create(SyncType::Single);
    for (int i = 0; i < 500 && !Config::instance().syncitems()[0].last_run();
         ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    Synchronize::destroy();
  }
};

} // namespace

TEST_F(ItemStatusTest, AStatusSurvivesWritingAndReading)
{
  const ItemStatus written{L"/quelle/a\tb",
                           L"/ziel",
                           NOON,
                           NOON - hours(3),
                           false,
                           7,
                           L"first line\nsecond\\line\ttab"};
  const fs::path file = item_status::file_path(root_, L"Fotos");

  ASSERT_TRUE(item_status::write(file, written));

  EXPECT_EQ(item_status::read(file), written);
  EXPECT_FALSE(fs::exists(file.wstring() + L".tmp"));
}

TEST_F(ItemStatusTest,
       ACarriageReturnInTheFirstErrorSurvives) // [ItemStatusTests.md#line-ends]
{
  const ItemStatus written{L"/quelle",
                           L"/ziel",
                           NOON,
                           std::nullopt,
                           true,
                           1,
                           L"erste\r\nzweite\rdritte"};
  const fs::path file = item_status::file_path(root_, L"Fotos");

  ASSERT_TRUE(item_status::write(file, written));

  EXPECT_EQ(item_status::read(file), written);
}

TEST_F(
    ItemStatusTest,
    AStatusThatCannotBeWrittenLeavesNothingBehind) // [ItemStatusTests.md#not-writable]
{
  const fs::path in_the_way = root_ / "datei";
  std::ofstream(in_the_way) << "kein Verzeichnis";
  const fs::path file = item_status::file_path(in_the_way, L"Fotos");

  EXPECT_FALSE(item_status::write(
      file, {L"/quelle", L"/ziel", NOON, std::nullopt, true, 0, L""}));

  EXPECT_FALSE(item_status::read(file).has_value());
  EXPECT_TRUE(fs::is_regular_file(in_the_way));
}

TEST_F(ItemStatusTest, AStatusWithoutSuccessHasNone)
{
  const fs::path file = item_status::file_path(root_, L"Fotos");
  ASSERT_TRUE(
      item_status::write(file, {L"/quelle", L"/ziel", NOON, std::nullopt, true,
                                1, L"Zugriff verweigert"}));

  const std::optional<ItemStatus> read = item_status::read(file);

  ASSERT_TRUE(read.has_value());
  EXPECT_FALSE(read->last_success.has_value());
}

TEST_F(ItemStatusTest,
       AMissingOrDamagedFileIsNoStatus) // [ItemStatusTests.md#damaged]
{
  const fs::path file = item_status::file_path(root_, L"Fotos");
  EXPECT_FALSE(item_status::read(file).has_value());
  for (const char *content :
       {"", "something else\n", "autofilesync-item-status 1\nsource\t/a\n",
        "autofilesync-item-status "
        "1\nsource\t/a\ntarget\t/"
        "b\nlast_pass\tsoon\nreachable\t1\nerrors\t0\nfirst_error\t\n"}) {
    tu::write_text_file(file, content);
    EXPECT_FALSE(item_status::read(file).has_value()) << content;
  }
}

TEST_F(ItemStatusTest, AFailedPassKeepsTheTimeOfTheLastSuccess)
{
  const SyncItem item = tree();
  item_status::record(item, LastRun{}, NOON);
  item_status::record(item, failed(2, L"Datei gesperrt"), NOON + seconds(5));

  const std::optional<ItemStatus> status = item_status::of(item);

  ASSERT_TRUE(status.has_value());
  EXPECT_EQ(status->last_pass, NOON + seconds(5));
  EXPECT_EQ(status->last_success, NOON);
  EXPECT_EQ(status->errors, 2u);
  EXPECT_EQ(status->first_error, L"Datei gesperrt");
  EXPECT_EQ(item_status::kind(item, status), StatusKind::Errors);
}

TEST_F(
    ItemStatusTest,
    AnUnchangedOutcomeIsWrittenOnlyOncePerInterval) // [ItemStatusTests.md#write-interval]
{
  const SyncItem item = tree();
  item_status::record(item, LastRun{}, NOON);
  item_status::record(item, LastRun{},
                      NOON + item_status::WRITE_INTERVAL - seconds(1));
  EXPECT_EQ(item_status::of(item)->last_pass, NOON)
      << "nothing changed and the interval has not passed";

  item_status::record(item, LastRun{}, NOON + item_status::WRITE_INTERVAL);
  EXPECT_EQ(item_status::of(item)->last_pass,
            NOON + item_status::WRITE_INTERVAL);

  item_status::record(item, LastRun{false, 0, L"", std::nullopt},
                      NOON + item_status::WRITE_INTERVAL + seconds(1));
  EXPECT_FALSE(item_status::of(item)->reachable)
      << "a changed outcome is written at once";
}

TEST_F(ItemStatusTest,
       AStatusOfOtherPathsIsNotTheItems) // [ItemStatusTests.md#other-paths]
{
  SyncItem item = tree();
  item_status::record(item, LastRun{}, NOON);
  ASSERT_TRUE(item_status::of(item).has_value());

  item.target((root_ / "elsewhere").wstring());

  EXPECT_FALSE(item_status::of(item).has_value());
  item_status::record(item, failed(1, L"x"), NOON + seconds(1));
  EXPECT_FALSE(item_status::of(item)->last_success.has_value())
      << "the success belonged to the old target";
}

TEST_F(ItemStatusTest, ALongErrorIsCut)
{
  const SyncItem item = tree();
  item_status::record(
      item, failed(1, wstring(item_status::MAX_ERROR_CHARS + 50, L'x')), NOON);
  EXPECT_EQ(item_status::of(item)->first_error.size(),
            item_status::MAX_ERROR_CHARS);
}

TEST_F(ItemStatusTest, TheKindFollowsTheItemAndItsLastPass)
{
  SyncItem item = tree();
  const ItemStatus fine{item.source(), item.target(), NOON, NOON, true, 0, L""};
  ItemStatus unreachable = fine;
  unreachable.reachable = false;
  unreachable.errors = 1;
  ItemStatus errors = fine;
  errors.errors = 3;

  EXPECT_EQ(item_status::kind(item, std::nullopt), StatusKind::NeverRun);
  EXPECT_EQ(item_status::kind(item, fine), StatusKind::Succeeded);
  EXPECT_EQ(item_status::kind(item, unreachable), StatusKind::Unreachable)
      << "unreachable explains the error it caused";
  EXPECT_EQ(item_status::kind(item, errors), StatusKind::Errors);
  EXPECT_FALSE(item_status::problem(StatusKind::Succeeded));
  EXPECT_FALSE(item_status::problem(StatusKind::NeverRun));
  EXPECT_TRUE(item_status::problem(StatusKind::Unreachable));
  EXPECT_TRUE(item_status::problem(StatusKind::Errors));
  item.enabled(false);
  EXPECT_EQ(item_status::kind(item, errors), StatusKind::Inactive);
  EXPECT_FALSE(item_status::problem(StatusKind::Inactive));
}

TEST_F(ItemStatusTest, TheTextSaysHowLongAgo) // [ItemStatusTests.md#age]
{
  const SyncItem item = tree();
  const ItemStatus fine{item.source(), item.target(), NOON, NOON, true, 0, L""};
  const auto text_after = [&](seconds elapsed) {
    return item_status::text(item, fine, NOON + elapsed);
  };

  EXPECT_EQ(text_after(seconds(59)),
            translate("item_status_ok", {translate("age_now")}));
  EXPECT_EQ(text_after(seconds(-30)),
            translate("item_status_ok", {translate("age_now")}))
      << "a clock set back";
  EXPECT_EQ(text_after(minutes(1)),
            translate("item_status_ok", {translate("age_minutes", {L"1"})}));
  EXPECT_EQ(text_after(minutes(59)),
            translate("item_status_ok", {translate("age_minutes", {L"59"})}));
  EXPECT_EQ(text_after(hours(1)),
            translate("item_status_ok", {translate("age_hours", {L"1"})}));
  EXPECT_EQ(text_after(hours(47)),
            translate("item_status_ok", {translate("age_hours", {L"47"})}));
  EXPECT_EQ(text_after(hours(48)),
            translate("item_status_ok", {translate("age_days", {L"2"})}));
  EXPECT_EQ(text_after(hours(24 * 21)),
            translate("item_status_ok", {translate("age_days", {L"21"})}));
}

TEST_F(ItemStatusTest, TheTextNamesTheProblemAndTheLastSuccess)
{
  SyncItem item = tree();
  ItemStatus status{
      item.source(), item.target(), NOON, NOON - hours(5), false, 1, L"egal"};
  const wstring five_hours = translate("age_hours", {L"5"});

  EXPECT_EQ(item_status::text(item, std::nullopt, NOON),
            translate("item_status_never"));
  EXPECT_EQ(item_status::text(item, status, NOON),
            translate("item_status_unreachable", {five_hours}));
  status.reachable = true;
  status.errors = 4;
  status.first_error = L"Zugriff verweigert: brief.txt";
  EXPECT_EQ(item_status::text(item, status, NOON),
            translate("item_status_errors",
                      {L"4", five_hours, L"Zugriff verweigert: brief.txt"}));
  status.last_success.reset();
  EXPECT_EQ(item_status::text(item, status, NOON),
            translate("item_status_errors_never",
                      {L"4", L"Zugriff verweigert: brief.txt"}));
  status.reachable = false;
  EXPECT_EQ(item_status::text(item, status, NOON),
            translate("item_status_unreachable_never"));
  item.enabled(false);
  EXPECT_EQ(item_status::text(item, status, NOON), translate("inactive"));
}

TEST_F(ItemStatusTest,
       APassRecordsTheStatusAndAPreviewDoesNot) // [ItemStatusTests.md#pass]
{
  tu::write_text_file(source_dir_ / "bild.jpg", "inhalt", seconds(3600));
  Config::instance().add(tree());
  const SyncItem item = Config::instance().syncitems()[0];

  Synchronize::create(SyncType::Preview);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  Synchronize::destroy();
  EXPECT_FALSE(item_status::of(item).has_value())
      << "a preview synchronises nothing";

  const Time before = item_status::current_time();
  run_single_pass();

  ASSERT_TRUE(fs::exists(target_dir_ / "bild.jpg"));
  const std::optional<ItemStatus> status = item_status::of(item);
  ASSERT_TRUE(status.has_value());
  EXPECT_EQ(item_status::kind(item, status), StatusKind::Succeeded);
  EXPECT_GE(status->last_pass, before);
  EXPECT_EQ(status->last_success, status->last_pass);
}

TEST_F(
    ItemStatusTest,
    APassThatCannotReachTheSourceSaysSoAndKeepsTheLastSuccess) // [ItemStatusTests.md#unreachable]
{
  Config::instance().add(tree());
  const SyncItem item = Config::instance().syncitems()[0];
  item_status::record(item, LastRun{}, NOON);
  fs::remove_all(source_dir_);

  run_single_pass();

  const std::optional<ItemStatus> status = item_status::of(item);
  ASSERT_TRUE(status.has_value());
  EXPECT_EQ(item_status::kind(item, status), StatusKind::Unreachable);
  EXPECT_EQ(status->last_success, NOON);
}

TEST_F(ItemStatusTest,
       TheStatusLeavesWithTheItem) // [ItemStatusTests.md#leaves-with-item]
{
  Config::instance().add(tree(L"Fotos"));
  Config::instance().add(tree(L"Briefe"));
  for (const SyncItem &item : Config::instance().syncitems())
    item_status::record(item, LastRun{}, NOON);
  const fs::path fotos =
      item_status::file_path(item_status::directory(), L"Fotos");
  const fs::path briefe =
      item_status::file_path(item_status::directory(), L"Briefe");
  ASSERT_TRUE(fs::exists(fotos));
  ASSERT_TRUE(fs::exists(briefe));

  EXPECT_TRUE(Config::instance().erase_by_name(L"Fotos"));
  EXPECT_FALSE(fs::exists(fotos));
  EXPECT_TRUE(fs::exists(briefe));
  Config::instance().remove(0);
  EXPECT_FALSE(fs::exists(briefe));
}

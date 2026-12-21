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
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
import afs_core.sync_progress;

using namespace AFS_Core;

namespace {
constexpr uint64_t MEGABYTE = 1 << 20;
}

TEST(SyncProgressTests, NothingIsUnderWayAtFirst)
{
  const SyncProgress progress;

  const ProgressSnapshot snapshot = progress.snapshot();

  EXPECT_EQ(snapshot.files_done, 0u);
  EXPECT_TRUE(snapshot.active.empty());
}

TEST(SyncProgressTests, AnOpenLaneShowsItsItemAndItsFile)
{
  SyncProgress progress;
  const std::size_t lane = progress.open(L"Fotos");
  EXPECT_EQ(progress.snapshot().active.at(0).item, L"Fotos");
  EXPECT_TRUE(progress.snapshot().active.at(0).file.empty());

  progress.file(lane, L"/quelle/bild.jpg", 4 * MEGABYTE, 0);
  progress.copied(lane, MEGABYTE);

  const ProgressSnapshot snapshot = progress.snapshot();
  ASSERT_EQ(snapshot.active.size(), 1u);
  EXPECT_EQ(snapshot.active[0].lane, lane);
  EXPECT_EQ(snapshot.active[0].item, L"Fotos");
  EXPECT_EQ(snapshot.active[0].file, L"/quelle/bild.jpg");
  EXPECT_EQ(snapshot.active[0].size, 4 * MEGABYTE);
  EXPECT_EQ(snapshot.active[0].copied, MEGABYTE);
}

TEST(SyncProgressTests,
     TheCopiedBytesBelongToTheLatestFile) // [SyncProgressTests.md#latest-file]
{
  SyncProgress progress;
  const std::size_t lane = progress.open(L"Fotos");
  progress.file(lane, L"erste.jpg", MEGABYTE, 0);
  progress.copied(lane, MEGABYTE);

  progress.file(lane, L"zweite.jpg", 2 * MEGABYTE, 1);

  EXPECT_EQ(progress.snapshot().active.at(0).copied, 0u);
  EXPECT_EQ(progress.snapshot().active.at(0).size, 2 * MEGABYTE);
}

TEST(SyncProgressTests,
     AMessageWithoutAFileKeepsTheName) // [SyncProgressTests.md#no-file]
{
  SyncProgress progress;
  const std::size_t lane = progress.open(L"Fotos");
  progress.file(lane, L"bild.jpg", MEGABYTE, 0);

  progress.file(lane, L"", 3 * MEGABYTE, 0);

  EXPECT_EQ(progress.snapshot().active.at(0).file, L"bild.jpg");
  EXPECT_EQ(progress.snapshot().active.at(0).size, 3 * MEGABYTE);
}

TEST(SyncProgressTests,
     TheFilesOfARunningItemCountAsDone) // [SyncProgressTests.md#files_done]
{
  SyncProgress progress;
  const std::size_t fotos = progress.open(L"Fotos");
  const std::size_t musik = progress.open(L"Musik");

  progress.file(fotos, L"vierte.jpg", MEGABYTE, 3);
  progress.file(musik, L"drittes.mp3", MEGABYTE, 2);

  EXPECT_EQ(progress.snapshot().files_done, 5u);
}

TEST(SyncProgressTests,
     AClosedLaneLeavesItsFilesBehind) // [SyncProgressTests.md#files_done]
{
  SyncProgress progress;
  const std::size_t fotos = progress.open(L"Fotos");
  const std::size_t musik = progress.open(L"Musik");
  progress.file(fotos, L"vierte.jpg", MEGABYTE, 3);
  progress.file(musik, L"drittes.mp3", MEGABYTE, 2);

  progress.close(fotos, 4);

  const ProgressSnapshot snapshot = progress.snapshot();
  EXPECT_EQ(snapshot.files_done, 6u);
  ASSERT_EQ(snapshot.active.size(), 1u);
  EXPECT_EQ(snapshot.active[0].item, L"Musik");
}

TEST(SyncProgressTests,
     LanesAreGivenOutLowestFirstAndUsedAgain) // [SyncProgressTests.md#lanes]
{
  SyncProgress progress;
  EXPECT_EQ(progress.open(L"a"), 0u);
  EXPECT_EQ(progress.open(L"b"), 1u);
  EXPECT_EQ(progress.open(L"c"), 2u);

  progress.close(1, 0);

  EXPECT_EQ(progress.open(L"d"), 1u);
  EXPECT_EQ(progress.snapshot().active.at(1).item, L"d");
}

TEST(
    SyncProgressTests,
    WithoutAFreeLaneNothingIsShownAndNothingBreaks) // [SyncProgressTests.md#lanes]
{
  SyncProgress progress;
  for (std::size_t lane = 0; lane < SyncProgress::LANES; ++lane)
    ASSERT_EQ(progress.open(L"belegt"), lane);

  const std::size_t none = progress.open(L"zu viel");
  progress.file(none, L"datei", MEGABYTE, 7);
  progress.copied(none, MEGABYTE);
  progress.close(none, 9);

  EXPECT_EQ(none, SyncProgress::NO_LANE);
  EXPECT_EQ(progress.snapshot().active.size(), SyncProgress::LANES);
  EXPECT_EQ(progress.snapshot().files_done, 9u)
      << "the files still count, only the display has no place";
}

TEST(
    SyncProgressTests,
    ManyThreadsLoseNoFileAndTheCountNeverGoesBack) // [SyncProgressTests.md#threads]
{
  constexpr int ITEMS = 8;
  constexpr uint64_t FILES = 200;
  SyncProgress progress;
  std::atomic<bool> running{true};
  std::atomic<bool> went_back{false};
  std::thread reader([&] {
    uint64_t last = 0;
    while (running) {
      const uint64_t now = progress.snapshot().files_done;
      went_back = went_back || now < last;
      last = now;
    }
  });
  std::vector<std::thread> items;

  for (int item = 0; item < ITEMS; ++item)
    items.emplace_back([&progress, item] {
      const std::size_t lane = progress.open(std::to_wstring(item));
      for (uint64_t file = 0; file < FILES; ++file) {
        progress.file(lane, L"datei", MEGABYTE, file);
        progress.copied(lane, MEGABYTE);
      }
      progress.close(lane, FILES);
    });
  for (std::thread &item : items)
    item.join();
  running = false;
  reader.join();

  EXPECT_EQ(progress.snapshot().files_done, ITEMS * FILES);
  EXPECT_TRUE(progress.snapshot().active.empty());
  EXPECT_FALSE(went_back.load());
}

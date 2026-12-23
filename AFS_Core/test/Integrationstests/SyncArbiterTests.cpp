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
#include "ScopedEnv.h"
#include "ScopedLog.h"
#include "TestPaths.h"
#include <filesystem>
#include <atomic>
#include <stop_token>
#include <chrono>
#include <thread>
import afs_core.sync_arbiter;
import utilities.translation;
import utilities.str_util;

using namespace AFS_Core;

using namespace std::chrono_literals;

namespace {
std::chrono::milliseconds
time_acquire(SyncArbiter &arbiter, std::stop_token abort,
             bool &acquired) // [SyncArbiterTests.md#time_acquire]
{
  const auto start = std::chrono::steady_clock::now();
  acquired = arbiter.acquire(abort);
  return std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - start);
}
} // namespace

TEST(
    SyncArbiterTests,
    BackgroundWaitsWhileForegroundHolds) // [SyncArbiterTests.md#BackgroundWaitsWhileForegroundHolds]
{
  const std::stop_token abort;
  SyncArbiter foreground(SyncRole::Foreground);
  bool acquired = false;
  ASSERT_LT(time_acquire(foreground, abort, acquired).count(), 500);
  ASSERT_TRUE(acquired);

  std::atomic_bool background_entered{false};
  std::thread daemon([&]() {
    SyncArbiter background(SyncRole::Background);
    const std::stop_token no_abort;
    background.acquire(no_abort);
    background_entered = true;
    background.release();
  });
  std::this_thread::sleep_for(600ms);
  EXPECT_FALSE(background_entered.load())
      << "Der Hintergrunddienst haette pausieren muessen.";

  foreground.release();
  daemon.join();
  EXPECT_TRUE(background_entered.load())
      << "Nach dem Ende der GUI-Synchronisation muss der Dienst weiterlaufen.";
}

TEST(
    SyncArbiterTests,
    ForegroundWaitsForRunningBackgroundPass) // [SyncArbiterTests.md#ForegroundWaitsForRunningBackgroundPass]
{
  const std::stop_token abort;
  SyncArbiter background(SyncRole::Background);
  bool acquired = false;
  ASSERT_TRUE(background.acquire(abort));

  std::thread releaser([&]() {
    std::this_thread::sleep_for(700ms);
    background.release();
  });
  SyncArbiter foreground(SyncRole::Foreground);
  const auto waited = time_acquire(foreground, abort, acquired);
  releaser.join();

  EXPECT_TRUE(acquired);
  EXPECT_GE(waited.count(), 500)
      << "Die GUI haette auf den laufenden Durchlauf warten muessen.";
  foreground.release();
}

TEST(
    SyncArbiterTests,
    AbortEndsTheWaitInsteadOfBlocking) // [SyncArbiterTests.md#AbortEndsTheWaitInsteadOfBlocking]
{
  const std::stop_token abort;
  SyncArbiter foreground(SyncRole::Foreground);
  ASSERT_TRUE(foreground.acquire(abort));

  std::stop_source daemon_abort;
  bool acquired = true;
  std::chrono::milliseconds waited{0};
  std::thread daemon([&]() {
    SyncArbiter background(SyncRole::Background);
    waited = time_acquire(background, daemon_abort.get_token(), acquired);
  });
  std::this_thread::sleep_for(400ms);
  daemon_abort.request_stop();
  daemon.join();

  EXPECT_FALSE(acquired) << "acquire() muss bei Abbruch false liefern.";
  EXPECT_LT(waited.count(), 2000);
  foreground.release();
}

TEST(
    SyncArbiterTests,
    RepeatedAcquireOfTheSameHolderReturnsAtOnce) // [SyncArbiterTests.md#RepeatedAcquireOfTheSameHolderReturnsAtOnce]
{
  const std::stop_token abort;
  SyncArbiter foreground(SyncRole::Foreground);
  ASSERT_TRUE(foreground.acquire(abort));
  bool acquired = false;
  EXPECT_LT(time_acquire(foreground, abort, acquired).count(), 100);
  EXPECT_TRUE(acquired);
  foreground.release();
}

#ifdef _UNIX
TEST(
    SyncArbiterTests,
    UncreatableLockFileIsWarnedAboutAndDoesNotBlock) // [SyncArbiterTests.md#UncreatableLockFileIsWarnedAboutAndDoesNotBlock]
{
  namespace fs = std::filesystem;
  if (geteuid() == 0)
    GTEST_SKIP() << "root ignoriert Dateirechte";
  const fs::path root =
      fs::temp_directory_path() /
      ("autofilesync_arbiter_" + std::to_string(TestPaths::process_id()));
  fs::create_directories(root / "gesperrt");
  const tu::ScopedLog log(root / "arbiter.log");
  fs::permissions(root / "gesperrt",
                  fs::perms::owner_read | fs::perms::owner_exec);
  const std::stop_token abort;
  bool foreground_acquired = false;
  bool background_acquired = false;
  std::chrono::milliseconds waited{0};
  {
    const ScopedEnv locked_temp_dir(
        "TMPDIR",
        (root / "gesperrt").c_str()); // [SyncArbiterTests.md#locked-temp-dir]
    SyncArbiter foreground(SyncRole::Foreground);
    SyncArbiter background(SyncRole::Background);
    waited = time_acquire(foreground, abort, foreground_acquired) +
             time_acquire(background, abort, background_acquired);
  }

  EXPECT_TRUE(foreground_acquired);
  EXPECT_TRUE(background_acquired)
      << "ohne Sperrdatei darf der Dienst nicht fuer immer warten";
  EXPECT_LT(waited.count(), 500);
  EXPECT_NE(tu::read_text_file(log.path())
                .find(util::wstring_to_string(
                    translation::translate("arbiter_lock_file_failed"))),
            std::string::npos)
      << "der Benutzer muss erfahren, dass GUI und Dienst sich nicht mehr "
         "abstimmen";
  fs::permissions(root / "gesperrt", fs::perms::owner_all);
  fs::remove_all(root);
}
#endif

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
#include "SyncFileTests.h"
#include "ScopedConfig.h"
#include "SyncRunner.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <latch>
#include <thread>
#ifndef _WIN32
#include <unistd.h>
#endif
import afs_core.sync_file;
import afs_core.synchronize;
import afs_core.config;
import utilities.filesystem_util;
import utilities.str_util;
import utilities.logging;

using namespace AFS_Core;

using namespace SyncFileTests;
using namespace std::chrono;
namespace fs = std::filesystem;

TEST(SyncFileTests, CheckSyncNotExistingFile)
{
    log_debug(L"~~~ Start test: CheckSyncNotExistingFile");
	SyncItem si;
    si.sync_cycle(0);
	si.source(SOURCE_PATH_NAME);
	si.target(TARGET_DIR);
    tu::copy_file(RESOURCE_PATH_NAME, SOURCE_PATH_NAME);
    fs::create_directories(TARGET_DIR);  // [SyncFileTests.md#target-dir-must-exist]
    tu::erase_test_file(TARGET_PATH_NAME);
	std::size_t copy_count = 0;
	SyncFile test(si, copy_count, false, true);
	Synchronize::start();
	test();
    EXPECT_EQ(copy_count, 1);
    EXPECT_TRUE(fs::exists(TARGET_PATH_NAME));
	std::filesystem::remove(TARGET_PATH_NAME);
    std::filesystem::remove(SOURCE_PATH_NAME);
    log_debug(L"~~~ End test: CheckSyncNotExistingFile");
}

TEST(SyncFileTests, CheckNotSyncExistingFile)
{
	Synchronize::start();
	SyncItem si;
    si.sync_cycle(0);
	si.source(SOURCE_PATH_NAME);
	si.target(TARGET_DIR);
    tu::copy_file(RESOURCE_PATH_NAME, SOURCE_PATH_NAME);
    tu::copy_file(RESOURCE_PATH_NAME, TARGET_PATH_NAME);
	std::size_t copy_count = 0;
	SyncFile test(si, copy_count, false, true);
	test();
	EXPECT_EQ(copy_count, 0);
	std::filesystem::remove(TARGET_PATH_NAME);
    std::filesystem::remove(SOURCE_PATH_NAME);
}

TEST(SyncFileTests, CheckSyncChangedSizeFile)
{
	Synchronize::start();  // TODO CheckSyncChangedSizeFileSameSize
	SyncItem si;
    si.sync_cycle(0);
	si.source(SOURCE_PATH_NAME);
	si.target(TARGET_DIR);
    CompareItems ci;
    ci.size(true);
    si.compare_items(ci);
    tu::copy_file(LARGER_RESOURCE_PATH_NAME, SOURCE_PATH_NAME);  // [SyncFileTests.md#source-must-be-larger]
    tu::copy_file(RESOURCE_PATH_NAME, TARGET_PATH_NAME);
	std::size_t copy_count = 0;
	SyncFile test(si, copy_count, false, true);
	test();
	EXPECT_EQ(copy_count, 1);
	std::filesystem::remove(TARGET_PATH_NAME);
	std::filesystem::remove(TARGET_PATH_NAME +L".bak");
    std::filesystem::remove(SOURCE_PATH_NAME);
}

static void age_by_an_hour(const std::wstring& file)  // [SyncFileTests.md#age_by_an_hour]
{
    fs::last_write_time(file, fs::file_time_type::clock::now() - hours(1));
}

TEST(SyncFileTests, CheckSyncChangedFileTime)  // [SyncFileTests.md#age_by_an_hour]
{
    Synchronize::start();
    SyncItem si;
    si.sync_cycle(0);
    si.source(SOURCE_PATH_NAME);
    si.target(TARGET_DIR);
    CompareItems ci;
	ci.time(true);
    si.compare_items(ci);
    tu::copy_file(RESOURCE_PATH_NAME, SOURCE_PATH_NAME);
    EXPECT_TRUE(tu::copy_source_to_dest(RESOURCE_PATH_NAME, TARGET_PATH_NAME));
    age_by_an_hour(TARGET_PATH_NAME);
    EXPECT_TRUE(fsu::touch(SOURCE_PATH_NAME));
    std::size_t copy_count = 0;
    SyncFile test(si, copy_count, false, true);
    test();
    EXPECT_EQ(copy_count, 1);
    std::filesystem::remove(SOURCE_PATH_NAME);
    std::filesystem::remove(TARGET_PATH_NAME);
    std::filesystem::remove(TARGET_PATH_NAME + L".bak");
}

TEST(SyncFileTests, CheckSyncDoNotChangeTargetDirWithFile)
{
    Synchronize::start();
    SyncItem si;
    si.sync_cycle(0);
    si.source(SOURCE_PATH_NAME);
    si.target(TARGET_DIR);
    CompareItems ci;
    ci.time(true);
    si.compare_items(ci);
    tu::copy_file(RESOURCE_PATH_NAME, SOURCE_PATH_NAME);
    EXPECT_TRUE(tu::copy_source_to_dest(RESOURCE_PATH_NAME, TARGET_PATH_NAME));
    age_by_an_hour(TARGET_PATH_NAME);
    EXPECT_TRUE(fsu::touch(SOURCE_PATH_NAME));
    std::size_t copy_count = 0;
    SyncFile test(si, copy_count, false, true);
    test();
    EXPECT_EQ(copy_count, 1);
    EXPECT_TRUE(fs::exists(TARGET_PATH_NAME));
    std::filesystem::remove(SOURCE_PATH_NAME);
    std::filesystem::remove(TARGET_PATH_NAME);
    std::filesystem::remove(TARGET_PATH_NAME + L".bak");
}

TEST(SyncFileTests, CheckOnlyCountDoesNotCopy)  // [SyncFileTests.md#CheckOnlyCountDoesNotCopy]
{
    Synchronize::start();
    SyncItem si;
    si.sync_cycle(0);
    si.source(SOURCE_PATH_NAME);
    si.target(TARGET_DIR);
    tu::copy_file(RESOURCE_PATH_NAME, SOURCE_PATH_NAME);
    tu::erase_test_file(TARGET_PATH_NAME);
    std::size_t copy_count = 0;
    SyncFile test(si, copy_count, true, true); // only_count=true
    test();
    EXPECT_EQ(copy_count, 1); // still counted as "needs sync" ...
    EXPECT_FALSE(fs::exists(TARGET_PATH_NAME)); // ... but nothing was actually copied
    std::filesystem::remove(SOURCE_PATH_NAME);
}
TEST(SyncFileTests, FailedSshCopyRestoresBackupAndReportsFailure)  // [SyncFileTests.md#FailedSshCopyRestoresBackupAndReportsFailure]
{
    Synchronize::start();
    const tu::ScopedConfig config;
    SshAccount acc;  // [SyncFileTests.md#empty-host-fails-locally]
    acc.set_name("afx_bad_ssh");
    acc.set_host("");
    acc.set_user("nobody");
    acc.set_password("x");
    Config::instance().add(acc, true);

    fs::create_directories(TARGET_DIR);
    const std::wstring dest = TARGET_DIR + L"ssh_dest.txt";
    std::ofstream(util::wstring_to_string(dest)) << "original";
    const std::wstring source = L"afx_bad_ssh:/nonexistent/src.txt";

    SyncItem si;
    si.sync_cycle(0);
    si.source(source); // parses to an SshPath because the account exists
    si.target(dest);
    std::size_t copy_count = 0;
    SyncFile sf(si, copy_count);
    EXPECT_FALSE(sf.test_save_copy_file(source, dest));
    ASSERT_TRUE(fs::exists(dest)); // .bak rolled back over the destination
    {
        std::ifstream in(util::wstring_to_string(dest));  // [SyncFileTests.md#own-block-for-windows]
        std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        EXPECT_EQ(content, "original");
    }
    EXPECT_FALSE(fs::exists(dest + L".bak"));

    std::filesystem::remove(dest);
    auto accounts = Config::instance().ssh_accounts_snapshot();
    for (std::size_t i = 0; i < accounts.size(); ++i)
        if (accounts[i].name() == "afx_bad_ssh") { Config::instance().remove_ssh_account(i); break; }
}

namespace AFS_Core { fsu::FileInfoResult set_last_write_time(const fs::path& fn, const fs::file_time_type& modify_time, bool call_wait); }  // [SyncFileTests.md#set_last_write_time]

TEST(SyncFileTests, SetLastWriteTimeGivesUpOnPersistentError)  // [SyncFileTests.md#SetLastWriteTimeGivesUpOnPersistentError]
{
    Synchronize::start(); // stop not requested: the bounded retry path itself must terminate
    const auto start = std::chrono::steady_clock::now();
    const fsu::FileInfoResult refusal = set_last_write_time(L"/nonexistent_afx_dir/nonexistent.txt", fs::file_time_type::clock::now(), false);
    const auto elapsed = duration_cast<seconds>(std::chrono::steady_clock::now() - start);
    EXPECT_EQ(refusal, fsu::FileInfoResult::FileNotExist);
    EXPECT_LT(elapsed.count(), 10); // bounded (~1s with 10 x 100ms retries), not an endless loop
}

TEST(SyncFileTests, CopyDestToSourceDoesNotDoubleWaitForFiletime)  // [SyncFileTests.md#CopyDestToSourceDoesNotDoubleWaitForFiletime]
{
    Synchronize::start();
    const fs::path base = fs::path(TestPaths::scratch_dir()) / "filetime_wait";
    fs::remove_all(base);
    fs::create_directories(base);
    const std::wstring src_path = (base / "src.txt").wstring();
    const std::wstring dest_path = (base / "dest.txt").wstring();
    std::ofstream(util::wstring_to_string(src_path)) << "old content";
    std::ofstream(util::wstring_to_string(dest_path)) << "new content";

    SyncItem si;
    si.sync_cycle(0);
    si.source(src_path);
    si.target(dest_path);
    std::size_t copy_count = 0;
    SyncFile sf(si, copy_count);

    wait_for_updated_filetime_call_count = 0;
    sf.test_copy_dest_to_source(dest_path, src_path, 0);
    EXPECT_EQ(wait_for_updated_filetime_call_count.load(), 1);
    EXPECT_EQ(copy_count, 1u);

    fs::remove_all(base);
}

TEST(SyncFileTests, SyncExceptionWhatReturnsTheRealMessage)  // [SyncFileTests.md#SyncExceptionWhatReturnsTheRealMessage]
{
    SyncException ex(L"Testfehler: Umlaut äöü");
    EXPECT_STREQ(ex.what(), "Testfehler: Umlaut äöü");
    EXPECT_EQ(ex.get_message(), L"Testfehler: Umlaut äöü");
}

namespace {

class EmptyFileTest : public ::testing::Test {  // [SyncFileTests.md#EmptyFileTest]
protected:
    void SetUp() override
    {
        Synchronize::start();
        fs::create_directories(SOURCE_PATH);
        fs::create_directories(TARGET_DIR);
        tu::erase_test_file(SOURCE_PATH_NAME);
        tu::erase_test_file(TARGET_PATH_NAME);
        std::ofstream(util::wstring_to_string(SOURCE_PATH_NAME)).close(); // 0 Bytes
        ASSERT_TRUE(fs::exists(SOURCE_PATH_NAME));
        ASSERT_EQ(fs::file_size(SOURCE_PATH_NAME), 0u);
    }

    void TearDown() override
    {
        tu::erase_test_file(SOURCE_PATH_NAME);
        tu::erase_test_file(TARGET_PATH_NAME);
    }

    SyncItem item() const
    {
        SyncItem si;
        si.sync_cycle(0);
        si.sync_item_type(SyncItemType::File);
        si.source(SOURCE_PATH_NAME);
        si.target(TARGET_PATH_NAME);
        return si;
    }
};

} // namespace

TEST_F(EmptyFileTest, EmptySourceFileIsNotCopiedByDefault)  // [SyncFileTests.md#EmptySourceFileIsNotCopiedByDefault]
{
    SyncItem si = item();
    ASSERT_FALSE(si.sync_empty_files());
    std::size_t copy_count = 0;
    SyncFile(si, copy_count)();

    EXPECT_FALSE(fs::exists(TARGET_PATH_NAME))
        << "ohne das Flag darf eine leere Quelldatei das Ziel nicht erreichen";
}

TEST_F(EmptyFileTest, SyncEmptyFilesCopiesTheEmptySourceFile)  // [SyncFileTests.md#SyncEmptyFilesCopiesTheEmptySourceFile]
{
    SyncItem si = item();
    si.sync_empty_files(true);
    std::size_t copy_count = 0;
    SyncFile(si, copy_count)();

    ASSERT_TRUE(fs::exists(TARGET_PATH_NAME));
    EXPECT_EQ(fs::file_size(TARGET_PATH_NAME), 0u);
    EXPECT_EQ(copy_count, 1u) << "die kopierte Datei muss auch gezaehlt werden";
}

TEST_F(EmptyFileTest, EmptySourceDoesNotWipeANonEmptyTargetByDefault)  // [SyncFileTests.md#EmptySourceDoesNotWipeANonEmptyTargetByDefault]
{
    std::ofstream(util::wstring_to_string(TARGET_PATH_NAME)) << "wertvoller Inhalt";
    SyncItem si = item();
    std::size_t copy_count = 0;
    SyncFile(si, copy_count)();

    ASSERT_TRUE(fs::exists(TARGET_PATH_NAME));
    EXPECT_GT(fs::file_size(TARGET_PATH_NAME), 0u)
        << "eine leere Quelle darf einen vorhandenen Zielinhalt nicht loeschen";
}

TEST_F(EmptyFileTest, SyncEmptyFilesReplacesANonEmptyTarget)  // [SyncFileTests.md#SyncEmptyFilesReplacesANonEmptyTarget]
{
    std::ofstream(util::wstring_to_string(TARGET_PATH_NAME)) << "wird ersetzt";
    SyncItem si = item();
    si.sync_empty_files(true);
    std::size_t copy_count = 0;
    SyncFile(si, copy_count)();

    ASSERT_TRUE(fs::exists(TARGET_PATH_NAME));
    EXPECT_EQ(fs::file_size(TARGET_PATH_NAME), 0u);
}

TEST_F(EmptyFileTest, OnlyCountDoesNotCopyTheEmptyFile)  // [SyncFileTests.md#OnlyCountDoesNotCopyTheEmptyFile]
{
    SyncItem si = item();
    si.sync_empty_files(true);
    std::size_t copy_count = 0;
    SyncFile(si, copy_count, true)();

    EXPECT_EQ(copy_count, 1u);
    EXPECT_FALSE(fs::exists(TARGET_PATH_NAME));
}

namespace {

class NewerTargetTest : public ::testing::Test {  // [SyncFileTests.md#NewerTargetTest]
protected:
    const fs::path log_path_ = fs::temp_directory_path() / ("autofilesync_newertarget_" + std::to_string(getpid()) + ".log");
    std::wstring previous_log_path_;
    LogLevel previous_level_ = LogLevel::Info;

    void SetUp() override
    {
        Synchronize::start();
        previous_log_path_ = Logging::instance().get_log_file_path_name();
        previous_level_ = Logging::instance().get_log_level();
        fs::remove(log_path_);
        Logging::instance().set_log_file_path_name(log_path_.wstring());
        Logging::instance().set_log_level(LogLevel::Info);
        fs::create_directories(SOURCE_PATH);
        fs::create_directories(TARGET_DIR);
        std::ofstream(util::wstring_to_string(SOURCE_PATH_NAME)) << "alt";
        std::ofstream(util::wstring_to_string(TARGET_PATH_NAME)) << "neu";
        const auto target_time = fs::last_write_time(TARGET_PATH_NAME);
        fs::last_write_time(SOURCE_PATH_NAME, target_time);
        sync();  // [SyncFileTests.md#NewerTargetTest]
        fs::last_write_time(SOURCE_PATH_NAME, target_time - hours(1));
    }

    void TearDown() override
    {
        Logging::instance().set_log_level(previous_level_);
        Logging::instance().set_log_file_path_name(previous_log_path_);
        fs::remove(log_path_);
        tu::erase_test_file(SOURCE_PATH_NAME);
        tu::erase_test_file(TARGET_PATH_NAME);
    }

    void sync() const
    {
        SyncItem si;
        si.sync_cycle(0);
        si.sync_item_type(SyncItemType::File);
        si.source(SOURCE_PATH_NAME);
        si.target(TARGET_PATH_NAME);
        CompareItems by_time;
        by_time.content(false);
        by_time.size(false);
        by_time.time(true);
        si.compare_items(by_time);
        std::size_t copy_count = 0;
        SyncFile(si, copy_count)();
    }

    int reports() const
    {
        std::ifstream log(log_path_);
        const std::string target = util::wstring_to_string(TARGET_PATH_NAME);
        int count = 0;
        for (std::string line; std::getline(log, line);)
            if (line.find(target) != std::string::npos)
                ++count;
        return count;
    }
};

} // namespace

TEST_F(NewerTargetTest, NewerTargetIsReportedOnlyOnce)  // [SyncFileTests.md#NewerTargetIsReportedOnlyOnce]
{
    sync();
    sync();
    EXPECT_EQ(reports(), 1);
}

TEST_F(NewerTargetTest, NewerTargetIsReportedAgainAfterItWasResolved)  // [SyncFileTests.md#NewerTargetIsReportedAgainAfterItWasResolved]
{
    sync();
    const auto target_time = fs::last_write_time(TARGET_PATH_NAME);
    fs::last_write_time(SOURCE_PATH_NAME, target_time);
    sync();
    fs::last_write_time(SOURCE_PATH_NAME, target_time - hours(1));
    sync();
    EXPECT_EQ(reports(), 2);
}

namespace {

class StopDuringCopyTest : public ::testing::Test {  // [SyncFileTests.md#StopDuringCopyTest]
protected:
    static constexpr std::size_t LARGE_FILE_BYTES = 64u << 20;
    const fs::path base_ = fs::temp_directory_path() / ("autofilesync_stoptest_" + std::to_string(TestPaths::process_id()));
    const std::wstring source_ = (base_ / "gross.bin").wstring();
    const std::wstring target_ = (base_ / "ziel" / "gross.bin").wstring();
    const std::wstring backup_ = target_ + L".bak";

    void SetUp() override
    {
        fs::remove_all(base_);
        fs::create_directories(base_ / "ziel");
        tu::write_large_file(source_, LARGE_FILE_BYTES);
        Synchronize::start();
    }

    void TearDown() override
    {
        Synchronize::start();
        fs::remove_all(base_);
    }

    SyncItem item() const
    {
        SyncItem si;
        si.sync_cycle(0);
        si.sync_item_type(SyncItemType::File);
        si.source(source_);
        si.target(target_);
        return si;
    }

    std::size_t sync_and_stop_when(const SyncItem& si, const std::function<bool()>& copy_has_begun) const  // [SyncFileTests.md#sync_and_stop_when]
    {
        std::latch stopper_running(1);
        std::thread stopper([&] {
            stopper_running.count_down();
            while (!copy_has_begun())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            Synchronize::stop();
        });
        stopper_running.wait();  // [SyncFileTests.md#stopper-running]
        std::size_t copy_count = 0;
        SyncFile(si, copy_count)();
        stopper.join();
        return copy_count;
    }
};

} // namespace

TEST_F(StopDuringCopyTest, StopDuringTheCopyLeavesNoHalfFileInTheTarget)  // [SyncFileTests.md#StopDuringTheCopyLeavesNoHalfFileInTheTarget]
{
    const std::size_t copy_count = sync_and_stop_when(item(), [&] { return fs::exists(target_); });

    EXPECT_EQ(copy_count, 0u) << "die Kopie war schon fertig, bevor der Stopp ankam - die Datei muss groesser sein";
    EXPECT_FALSE(fs::exists(target_)) << "eine halb kopierte Datei darf nicht im Ziel zurueckbleiben";
    EXPECT_FALSE(fs::exists(backup_));
    EXPECT_EQ(fs::file_size(source_), LARGE_FILE_BYTES);
}

TEST_F(StopDuringCopyTest, StopDuringTheCopyRestoresTheOldTarget)  // [SyncFileTests.md#StopDuringTheCopyRestoresTheOldTarget]
{
    tu::write_text_file(target_, "alter Inhalt", hours(1));

    const std::size_t copy_count = sync_and_stop_when(item(), [&] { return fs::exists(backup_) && fs::exists(target_); });

    EXPECT_EQ(copy_count, 0u) << "die Kopie war schon fertig, bevor der Stopp ankam - die Datei muss groesser sein";
    ASSERT_TRUE(fs::exists(target_)) << "das alte Ziel muss zurueckkommen";
    EXPECT_EQ(tu::read_text_file(target_), "alter Inhalt");
    EXPECT_FALSE(fs::exists(backup_)) << "die Sicherung ist nach der Wiederherstellung ueberfluessig";
}

TEST_F(StopDuringCopyTest, StopBetweenTheFilesOfADirectoryLeavesTheRestForTheNextRun)  // [SyncFileTests.md#StopBetweenTheFilesOfADirectoryLeavesTheRestForTheNextRun]
{
    constexpr std::size_t FILES = 400;
    constexpr std::size_t FILE_BYTES = 200000;
    const fs::path many = base_ / "viele";
    const fs::path many_target = base_ / "viele_ziel";
    for (std::size_t i = 0; i < FILES; ++i)
        tu::write_text_file(many / ("datei" + std::to_string(i) + ".txt"), std::string(FILE_BYTES, 'x'));
    fs::create_directories(many_target);
    SyncItem si = item();
    si.sync_item_type(SyncItemType::Dir);
    si.source(many.wstring());
    si.target(many_target.wstring());
    auto one_file_arrived = [&] {
        std::error_code ec;
        for (const fs::directory_entry& copied : fs::directory_iterator(many_target, ec))
            if (copied.file_size(ec) == FILE_BYTES)
                return true;
        return false;
    };
    std::thread stopper([&] {
        while (!one_file_arrived())  // [SyncFileTests.md#StopBetweenTheFilesOfADirectoryLeavesTheRestForTheNextRun]
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        Synchronize::stop();
    });

    const std::size_t first_run = tu::run_sync(si);

    stopper.join();
    EXPECT_GT(first_run, 0u);
    ASSERT_LT(first_run, FILES) << "der Lauf war schon fertig, bevor der Stopp ankam - es muessen mehr Dateien sein";
    for (const fs::directory_entry& copied : fs::directory_iterator(many_target))
        EXPECT_EQ(copied.file_size(), FILE_BYTES) << copied.path() << " ist nur halb angekommen";
    Synchronize::start();
    EXPECT_EQ(first_run + tu::run_sync(si), FILES) << "der naechste Lauf muss genau die liegengebliebenen Dateien nachholen";
}

TEST_F(StopDuringCopyTest, StopDuringAMoveKeepsTheSource)  // [SyncFileTests.md#StopDuringAMoveKeepsTheSource]
{
    SyncItem si = item();
    si.del_aftercopy(true);

    const std::size_t copy_count = sync_and_stop_when(si, [&] { return fs::exists(target_); });

    EXPECT_EQ(copy_count, 0u) << "die Kopie war schon fertig, bevor der Stopp ankam - die Datei muss groesser sein";
    EXPECT_TRUE(fs::exists(source_)) << "ohne vollstaendige Kopie darf die Quelle nicht geloescht werden";
    EXPECT_EQ(fs::file_size(source_), LARGE_FILE_BYTES);
    EXPECT_FALSE(fs::exists(target_));
}

/*
 * Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of Utilities, the general-purpose helpers of AutoFileSync.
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
#include <UtilitiesConfig.h>
#include <cerrno>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <ScopedEnv.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>
#include <tuple>
import utilities.filesystem_util;
import utilities.str_util;
import utilities.translation;
import utilities.file_time;
import utilities.system_info;

using namespace AFS_Core;

namespace fs = std::filesystem;

namespace {

class FilesystemUtilTest : public ::testing::Test {
protected:
  fs::path root_;

  void SetUp() override
  {
    root_ = fs::temp_directory_path() / "filesystemutil_test";
    fs::remove_all(root_);
    fs::create_directories(root_);
  }

  void TearDown() override { fs::remove_all(root_); }

  static std::string tu_content(const fs::path &file)
  {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
  }

  fs::path create_file(const std::string &name,
                       const std::string &content) const
  {
    const fs::path pathname = root_ / name;
    std::ofstream(pathname, std::ios::binary) << content;
    return pathname;
  }
};

TEST_F(FilesystemUtilTest, FileExistsSeesFilesAndDirectories)
{
  const fs::path pathname = create_file("data.txt", "content");

  EXPECT_TRUE(fsu::file_exists(pathname.wstring()));
  EXPECT_TRUE(fsu::file_exists(root_.wstring()));
  EXPECT_FALSE(fsu::file_exists((root_ / "missing.txt").wstring()));
  EXPECT_FALSE(fsu::file_exists(L""));
}

TEST_F(FilesystemUtilTest, FileinfoReportsSizeAndWriteTime)
{
  const fs::path pathname = create_file("data.txt", "content");
  const fs::file_time_type modify_time = file_time::to_file_time(1700000000);
  fs::last_write_time(pathname, modify_time);
  uint64_t filesize = 0;
  fs::file_time_type last_write_time;

  EXPECT_EQ(fsu::fileinfo(pathname.wstring(), filesize, last_write_time),
            fsu::FileInfoResult::OK);

  EXPECT_EQ(filesize, 7u);
  EXPECT_TRUE(file_time::equal(last_write_time, modify_time));
}

TEST_F(FilesystemUtilTest, FileinfoHandlesUmlautsInTheName)
{
  const fs::path pathname = root_ / L"Prüfung äöü.txt";
  std::ofstream(pathname) << "abc";
  uint64_t filesize = 0;
  fs::file_time_type last_write_time;

  EXPECT_EQ(fsu::fileinfo(pathname.wstring(), filesize, last_write_time),
            fsu::FileInfoResult::OK);

  EXPECT_EQ(filesize, 3u);
}

TEST_F(
    FilesystemUtilTest,
    FileinfoLeavesTheOutputUntouchedForAMissingFile) // [FilesystemUtilTests.md#FileinfoLeavesTheOutputUntouchedForAMissingFile]
{
  uint64_t filesize = 42;
  fs::file_time_type last_write_time;

  EXPECT_EQ(fsu::fileinfo((root_ / "missing.txt").wstring(), filesize,
                          last_write_time),
            fsu::FileInfoResult::FileNotExist);

  EXPECT_EQ(filesize, 42u);
}

TEST_F(
    FilesystemUtilTest,
    FileinfoTellsAMissingDirectoryFromAMissingFile) // [FilesystemUtilTests.md#FileinfoTellsAMissingDirectoryFromAMissingFile]
{
  uint64_t filesize = 42;
  fs::file_time_type last_write_time;
  create_file("plain.txt", "content");

  EXPECT_EQ(fsu::fileinfo((root_ / "gone" / "missing.txt").wstring(), filesize,
                          last_write_time),
            fsu::FileInfoResult::DirectoryNotExist);
  EXPECT_EQ(fsu::fileinfo((root_ / "gone" / "deeper" / "missing.txt").wstring(),
                          filesize, last_write_time),
            fsu::FileInfoResult::DirectoryNotExist);
  EXPECT_EQ(fsu::fileinfo((root_ / "plain.txt" / "missing.txt").wstring(),
                          filesize, last_write_time),
            fsu::FileInfoResult::DirectoryNotExist)
      << "a file where the directory should be is no directory either";
  EXPECT_EQ(fsu::fileinfo((root_ / "missing.txt").wstring(), filesize,
                          last_write_time),
            fsu::FileInfoResult::FileNotExist);
  EXPECT_EQ(filesize, 42u);
}

TEST_F(FilesystemUtilTest, FileinfoOfADirectoryThatExistsIsNotAMissingDirectory)
{
  uint64_t filesize = 0;
  fs::file_time_type last_write_time;
  fs::create_directories(root_ / "there");

  EXPECT_EQ(fsu::fileinfo((root_ / "there" / "missing.txt").wstring(), filesize,
                          last_write_time),
            fsu::FileInfoResult::FileNotExist);
}

#ifndef _WIN32
TEST_F(
    FilesystemUtilTest,
    FileinfoTellsARefusedFileFromAMissingOne) // [FilesystemUtilTests.md#FileinfoTellsARefusedFileFromAMissingOne]
{
  if (geteuid() == 0)
    GTEST_SKIP() << "root is refused nothing";
  uint64_t filesize = 42;
  fs::file_time_type last_write_time;
  fs::create_directories(root_ / "locked" / "deeper");
  std::ofstream(root_ / "locked" / "there.txt") << "content";
  fs::permissions(root_ / "locked", fs::perms::none);

  const fsu::FileInfoResult there = fsu::fileinfo(
      (root_ / "locked" / "there.txt").wstring(), filesize, last_write_time);
  const fsu::FileInfoResult missing = fsu::fileinfo(
      (root_ / "locked" / "missing.txt").wstring(), filesize, last_write_time);
  const fsu::FileInfoResult deeper =
      fsu::fileinfo((root_ / "locked" / "deeper" / "missing.txt").wstring(),
                    filesize, last_write_time);
  fs::permissions(root_ / "locked", fs::perms::owner_all);

  EXPECT_EQ(there, fsu::FileInfoResult::PermissionDenied);
  EXPECT_EQ(missing, fsu::FileInfoResult::PermissionDenied)
      << "behind a locked directory nothing is known to be missing";
  EXPECT_EQ(deeper, fsu::FileInfoResult::PermissionDenied);
  EXPECT_EQ(filesize, 42u);
}

TEST_F(
    FilesystemUtilTest,
    FileinfoOfAFileThatMayNotBeReadStillAnswers) // [FilesystemUtilTests.md#FileinfoOfAFileThatMayNotBeReadStillAnswers]
{
  uint64_t filesize = 0;
  fs::file_time_type last_write_time;
  const fs::path pathname = create_file("secret.txt", "content");
  fs::permissions(pathname, fs::perms::none);

  EXPECT_EQ(fsu::fileinfo(pathname.wstring(), filesize, last_write_time),
            fsu::FileInfoResult::OK);
  EXPECT_EQ(filesize, 7u);
}
#endif

TEST(
    FilesystemUtilTests,
    ReasonForFailureTellsLockedFromRefusedFromMissing) // [FilesystemUtilTests.md#ReasonForFailureTellsLockedFromRefusedFromMissing]
{
  using fsu::FileInfoResult;
  EXPECT_EQ(fsu::reason_for_failure(
                std::make_error_code(std::errc::permission_denied)),
            FileInfoResult::PermissionDenied);
  EXPECT_EQ(fsu::reason_for_failure(
                std::make_error_code(std::errc::no_such_file_or_directory)),
            FileInfoResult::FileNotExist);
  EXPECT_EQ(fsu::reason_for_failure(
                std::make_error_code(std::errc::too_many_files_open)),
            FileInfoResult::ErrorReadFileInfo);
  EXPECT_EQ(fsu::reason_for_failure(
                std::make_error_code(std::errc::no_space_on_device)),
            FileInfoResult::DiskFull);
#ifdef _WIN32
  EXPECT_EQ(
      fsu::reason_for_failure(std::error_code(112, std::system_category())),
      FileInfoResult::DiskFull)
      << "ERROR_DISK_FULL";
  EXPECT_EQ(
      fsu::reason_for_failure(std::error_code(39, std::system_category())),
      FileInfoResult::DiskFull)
      << "ERROR_HANDLE_DISK_FULL";
  EXPECT_EQ(
      fsu::reason_for_failure(std::error_code(1295, std::system_category())),
      FileInfoResult::DiskFull)
      << "ERROR_DISK_QUOTA_EXCEEDED";
  EXPECT_EQ(
      fsu::reason_for_failure(std::error_code(32, std::system_category())),
      FileInfoResult::FileLocked)
      << "ERROR_SHARING_VIOLATION";
  EXPECT_EQ(
      fsu::reason_for_failure(std::error_code(33, std::system_category())),
      FileInfoResult::FileLocked)
      << "ERROR_LOCK_VIOLATION";
#else
  EXPECT_EQ(
      fsu::reason_for_failure(std::error_code(EDQUOT, std::generic_category())),
      FileInfoResult::DiskFull)
      << "a used-up quota is a full disk to the user";
  EXPECT_EQ(
      fsu::reason_for_failure(std::make_error_code(std::errc::text_file_busy)),
      FileInfoResult::FileLocked);
  EXPECT_EQ(fsu::reason_for_failure(
                std::make_error_code(std::errc::device_or_resource_busy)),
            FileInfoResult::FileLocked);
#endif
}

TEST(
    FilesystemUtilTests,
    WhatThePlaceCannotDoAndWhatIsNoFileAreReasonsOfTheirOwn) // [FilesystemUtilTests.md#WhatThePlaceCannotDoAndWhatIsNoFileAreReasonsOfTheirOwn]
{
  using fsu::FileInfoResult;
  for (const std::errc unsupported :
       {std::errc::not_supported, std::errc::operation_not_supported,
        std::errc::function_not_supported}) {
    EXPECT_EQ(fsu::reason_for_failure(std::make_error_code(unsupported)),
              FileInfoResult::UnsupportedOperation);
    EXPECT_EQ(fsu::reason_for_write_failure(std::make_error_code(unsupported)),
              FileInfoResult::UnsupportedOperation);
  }
  uint64_t size = 0;
  std::filesystem::file_time_type time;
  EXPECT_EQ(fsu::fileinfo(std::filesystem::temp_directory_path().wstring(),
                          size, time),
            FileInfoResult::InvalidFileType)
      << "ein Verzeichnis ist keine Datei";
#ifndef _WIN32
  const std::filesystem::path pipe = std::filesystem::temp_directory_path() /
                                     ("afs_fifo_" + std::to_string(getpid()));
  ASSERT_EQ(mkfifo(pipe.c_str(), 0600), 0);
  const FileInfoResult of_pipe = fsu::fileinfo(pipe.wstring(), size, time);
  std::filesystem::remove(pipe);
  EXPECT_EQ(of_pipe, FileInfoResult::InvalidFileType);
#endif
}

TEST(
    FilesystemUtilTests,
    AReadOnlyFilesystemIsAReasonOfItsOwn) // [FilesystemUtilTests.md#AReadOnlyFilesystemIsAReasonOfItsOwn]
{
  using fsu::FileInfoResult;
  const std::error_code read_only =
      std::make_error_code(std::errc::read_only_file_system);
  EXPECT_EQ(fsu::reason_for_failure(read_only),
            FileInfoResult::ReadOnlyFilesystem);
  EXPECT_EQ(fsu::reason_for_write_failure(read_only),
            FileInfoResult::ReadOnlyFilesystem);
  EXPECT_EQ(fsu::failure_text(read_only),
            translation::translate("filesystem_read_only"));
  EXPECT_EQ(fsu::make_error_message(FileInfoResult::ReadOnlyFilesystem),
            translation::translate("filesystem_read_only"));
  EXPECT_EQ(fsu::make_error_message(FileInfoResult::RecycleBinFull),
            translation::translate("recycle_bin_full"));
#ifdef _WIN32
  EXPECT_EQ(
      fsu::reason_for_failure(std::error_code(19, std::system_category())),
      FileInfoResult::ReadOnlyFilesystem)
      << "ERROR_WRITE_PROTECT";
#endif
  fsu::set_permissions_error_for_test(read_only);
  const FileInfoResult rights =
      fsu::permissions_refusal(L"egal", std::filesystem::perms::owner_all);
  fsu::set_permissions_error_for_test(std::nullopt);
  fsu::set_write_time_error_for_test(read_only);
  const FileInfoResult time = fsu::write_time_refusal(
      L"egal", std::filesystem::file_time_type::clock::now());
  fsu::set_write_time_error_for_test(std::nullopt);
  EXPECT_EQ(rights, FileInfoResult::ReadOnlyFilesystem)
      << "nicht CannotSetFileAttributes: der Grund gilt fuer das ganze "
         "Laufwerk";
  EXPECT_EQ(time, FileInfoResult::ReadOnlyFilesystem);
}

TEST(
    FilesystemUtilTests,
    ReadOnlyFilesystemIsToldForTheTestRootAndEverythingBelow) // [FilesystemUtilTests.md#ReadOnlyFilesystemIsToldForTheTestRootAndEverythingBelow]
{
  const std::filesystem::path root =
      std::filesystem::temp_directory_path() / "afs_read_only_root";
  EXPECT_FALSE(
      fsu::read_only_filesystem(std::filesystem::temp_directory_path()));
  EXPECT_FALSE(fsu::read_only_filesystem(root / "gibt" / "es" / "nicht"))
      << "ein fehlender Pfad wird am vorhandenen Teil gemessen";
  EXPECT_FALSE(fsu::read_only_filesystem({}));
  fsu::set_read_only_filesystem_for_test(root);
  const bool at_root = fsu::read_only_filesystem(root);
  const bool below = fsu::read_only_filesystem(root / "a" / "b.txt");
  const bool beside = fsu::read_only_filesystem(
      std::filesystem::temp_directory_path() / "afs_read_only_root_daneben");
  fsu::set_read_only_filesystem_for_test(std::nullopt);
  EXPECT_TRUE(at_root);
  EXPECT_TRUE(below);
  EXPECT_FALSE(beside) << "ein Name mit gleichem Anfang liegt nicht darunter";
  EXPECT_FALSE(fsu::read_only_filesystem(root))
      << "die Vorgabe ist zurueckgenommen";
}

#ifdef __linux__
namespace {
std::optional<std::filesystem::path>
read_only_mount() // [FilesystemUtilTests.md#ARealReadOnlyMountIsRecognized]
{
  std::ifstream mounts("/proc/self/mounts");
  std::string device, directory, type, options;
  for (std::string rest; mounts >> device >> directory >> type >> options &&
                         std::getline(mounts, rest);) {
    const bool read_only = options == "ro" || options.rfind("ro,", 0) == 0;
    std::error_code ec;
    if (read_only && directory.find('\\') == std::string::npos &&
        std::filesystem::is_directory(directory, ec))
      return directory;
  }
  return std::nullopt;
}
} // namespace

TEST(
    FilesystemUtilTests,
    ARealReadOnlyMountIsRecognized) // [FilesystemUtilTests.md#ARealReadOnlyMountIsRecognized]
{
  const std::optional<std::filesystem::path> mount = read_only_mount();
  if (!mount)
    GTEST_SKIP()
        << "auf diesem Rechner ist kein Dateisystem nur lesbar eingehaengt";
  EXPECT_TRUE(fsu::read_only_filesystem(*mount)) << mount->string();
  EXPECT_TRUE(
      fsu::read_only_filesystem(*mount / "afs-gibt-es-nicht" / "datei.txt"))
      << mount->string();
}
#endif

TEST(
    FilesystemUtilTests,
    ReasonForWriteFailureKeepsKnownReasonsAndCallsTheRestAWriteError) // [FilesystemUtilTests.md#ReasonForWriteFailureKeepsKnownReasonsAndCallsTheRestAWriteError]
{
  using fsu::FileInfoResult;
  EXPECT_EQ(fsu::reason_for_write_failure(
                std::make_error_code(std::errc::too_many_files_open)),
            FileInfoResult::ErrorWriteFileInfo);
  EXPECT_EQ(fsu::reason_for_write_failure(
                std::make_error_code(std::errc::invalid_argument)),
            FileInfoResult::ErrorWriteFileInfo);
  EXPECT_EQ(fsu::reason_for_write_failure(
                std::make_error_code(std::errc::permission_denied)),
            FileInfoResult::PermissionDenied);
  EXPECT_EQ(fsu::reason_for_write_failure(
                std::make_error_code(std::errc::no_such_file_or_directory)),
            FileInfoResult::FileNotExist);
  EXPECT_EQ(fsu::reason_for_write_failure(
                std::make_error_code(std::errc::no_space_on_device)),
            FileInfoResult::DiskFull);
#ifdef WIN32
  EXPECT_EQ(fsu::reason_for_write_failure(
                std::make_error_code(std::errc::device_or_resource_busy)),
            FileInfoResult::ErrorWriteFileInfo);
#else
  EXPECT_EQ(fsu::reason_for_write_failure(
                std::make_error_code(std::errc::device_or_resource_busy)),
            FileInfoResult::FileLocked);
#endif
}

TEST_F(
    FilesystemUtilTest,
    WriteTimeRefusalSetsTheTimeOrSaysWhyNot) // [FilesystemUtilTests.md#WriteTimeRefusalSetsTheTimeOrSaysWhyNot]
{
  const fs::path file = create_file("stamped.txt", "content");
  const fs::file_time_type hour_ago =
      fs::last_write_time(file) - std::chrono::hours(1);

  EXPECT_EQ(fsu::write_time_refusal(file.wstring(), hour_ago),
            fsu::FileInfoResult::OK);
  EXPECT_EQ(fs::last_write_time(file), hour_ago);
  EXPECT_EQ(
      fsu::write_time_refusal((root_ / "missing.txt").wstring(), hour_ago),
      fsu::FileInfoResult::FileNotExist);
}

TEST_F(
    FilesystemUtilTest,
    WriteTimeErrorForTestRefusesWithoutTouchingTheFile) // [FilesystemUtilTests.md#WriteTimeErrorForTestRefusesWithoutTouchingTheFile]
{
  const fs::path file = create_file("stamped.txt", "content");
  const fs::file_time_type before = fs::last_write_time(file);

  fsu::set_write_time_error_for_test(
      std::make_error_code(std::errc::invalid_argument));
  const fsu::FileInfoResult refused =
      fsu::write_time_refusal(file.wstring(), before - std::chrono::hours(1));
  fsu::set_write_time_error_for_test(std::nullopt);

  EXPECT_EQ(refused, fsu::FileInfoResult::ErrorWriteFileInfo);
  EXPECT_EQ(fs::last_write_time(file), before);
  EXPECT_EQ(
      fsu::write_time_refusal(file.wstring(), before - std::chrono::hours(1)),
      fsu::FileInfoResult::OK)
      << "the test value is gone again";
}

TEST_F(
    FilesystemUtilTest,
    CompareContentTellsDifferentFromNotReadable) // [FilesystemUtilTests.md#CompareContentTellsDifferentFromNotReadable]
{
  const fs::path original = create_file("a.bin", "content");
  const fs::path copy = create_file("b.bin", "content");
  const fs::path changed = create_file("c.bin", "c0ntent");
  const std::wstring missing = (root_ / "missing.bin").wstring();

  const fsu::ContentComparison same =
      fsu::compare_content(original.wstring(), copy.wstring());
  const fsu::ContentComparison different =
      fsu::compare_content(original.wstring(), changed.wstring());
  const fsu::ContentComparison second_missing =
      fsu::compare_content(original.wstring(), missing);
  const fsu::ContentComparison first_missing =
      fsu::compare_content(missing, original.wstring());

  EXPECT_TRUE(same.equal);
  EXPECT_EQ(same.refusal, fsu::FileInfoResult::OK);
  EXPECT_FALSE(different.equal);
  EXPECT_EQ(different.refusal, fsu::FileInfoResult::OK)
      << "two files that differ were both read";
  EXPECT_FALSE(second_missing.equal);
  EXPECT_EQ(second_missing.refusal, fsu::FileInfoResult::FileNotExist);
  EXPECT_EQ(second_missing.refused_file, missing);
  EXPECT_EQ(first_missing.refusal, fsu::FileInfoResult::FileNotExist);
  EXPECT_EQ(first_missing.refused_file, missing);
}

#ifndef _WIN32
TEST_F(
    FilesystemUtilTest,
    FileThatDoesNotOpenIsRefusedNotDifferent) // [FilesystemUtilTests.md#FileThatDoesNotOpenIsRefusedNotDifferent]
{
  if (geteuid() == 0)
    GTEST_SKIP() << "root is refused nothing";
  const fs::path open = create_file("a.bin", "content");
  const fs::path closed = create_file("b.bin", "content");
  fs::permissions(closed, fs::perms::none);

  const fsu::ContentComparison first =
      fsu::compare_content(closed.wstring(), open.wstring());
  const fsu::ContentComparison second =
      fsu::compare_content(open.wstring(), closed.wstring());

  EXPECT_EQ(fsu::read_refusal(open.wstring()), fsu::FileInfoResult::OK);
  EXPECT_EQ(fsu::read_refusal(closed.wstring()),
            fsu::FileInfoResult::PermissionDenied);
  EXPECT_EQ(fsu::read_refusal((root_ / "missing.bin").wstring()),
            fsu::FileInfoResult::FileNotExist);
  EXPECT_EQ(first.refusal, fsu::FileInfoResult::PermissionDenied);
  EXPECT_EQ(first.refused_file, closed.wstring());
  EXPECT_EQ(second.refusal, fsu::FileInfoResult::PermissionDenied);
  EXPECT_EQ(second.refused_file, closed.wstring());
  EXPECT_FALSE(first.equal || second.equal);
  EXPECT_FALSE(fsu::files_equal(open.wstring(), closed.wstring()))
      << "files_equal() keeps its answer for callers that only verify a copy";
}
#endif

TEST_F(
    FilesystemUtilTest,
    CreateDirectoryRefusalSaysWhyADirectoryIsNotThere) // [FilesystemUtilTests.md#CreateDirectoryRefusalSaysWhyADirectoryIsNotThere]
{
  std::error_code ec;
  create_file("plain.txt", "content");

  EXPECT_EQ(fsu::create_directory_refusal(root_ / "new" / "deeper", ec),
            fsu::FileInfoResult::OK);
  EXPECT_TRUE(fs::is_directory(root_ / "new" / "deeper"));
  EXPECT_EQ(fsu::create_directory_refusal(root_ / "new", ec),
            fsu::FileInfoResult::OK)
      << "a directory that is there needs no creating";
  EXPECT_FALSE(ec);
  EXPECT_EQ(fsu::create_directory_refusal(root_ / "plain.txt", ec),
            fsu::FileInfoResult::CannotCreateDirectory)
      << "a file bears the name";
  EXPECT_TRUE(ec);
  EXPECT_EQ(fsu::create_directory_refusal(root_ / "plain.txt" / "below", ec),
            fsu::FileInfoResult::CannotCreateDirectory);
  EXPECT_EQ(tu_content(root_ / "plain.txt"), "content");
}

#ifndef _WIN32
TEST_F(FilesystemUtilTest, CreateDirectoryRefusalTellsARefusalFromOtherFailures)
{
  if (geteuid() == 0)
    GTEST_SKIP() << "root is refused nothing";
  std::error_code ec;
  fs::create_directories(root_ / "locked");
  fs::permissions(root_ / "locked",
                  fs::perms::owner_read | fs::perms::owner_exec);

  const fsu::FileInfoResult refusal =
      fsu::create_directory_refusal(root_ / "locked" / "new", ec);
  fs::permissions(root_ / "locked", fs::perms::owner_all);

  EXPECT_EQ(refusal, fsu::FileInfoResult::PermissionDenied);
  EXPECT_FALSE(fs::exists(root_ / "locked" / "new"));
}
#endif

TEST(
    FilesystemUtilTests,
    FailureTextNamesKnownReasonsAndFallsBackToTheSystem) // [FilesystemUtilTests.md#FailureTextNamesKnownReasonsAndFallsBackToTheSystem]
{
  using fsu::FileInfoResult;
  const std::error_code unnamed =
      std::make_error_code(std::errc::too_many_files_open);

  EXPECT_EQ(
      fsu::failure_text(std::make_error_code(std::errc::permission_denied)),
      fsu::make_error_message(FileInfoResult::PermissionDenied));
  EXPECT_EQ(fsu::failure_text(
                std::make_error_code(std::errc::no_such_file_or_directory)),
            fsu::make_error_message(FileInfoResult::FileNotExist));
  EXPECT_EQ(
      fsu::failure_text(std::make_error_code(std::errc::no_space_on_device)),
      fsu::make_error_message(FileInfoResult::DiskFull));
  EXPECT_EQ(fsu::failure_text(std::make_error_code(std::errc::file_too_large)),
            fsu::make_error_message(FileInfoResult::FileTooLarge));
  EXPECT_EQ(fsu::failure_text(std::make_error_code(std::errc::io_error)),
            fsu::make_error_message(FileInfoResult::DeviceError));
  EXPECT_EQ(util::wstring_to_string(fsu::failure_text(unnamed)),
            unnamed.message())
      << "an error without a text of its own keeps the system's";
  EXPECT_EQ(fsu::failure_text(std::error_code()),
            fsu::make_error_message(FileInfoResult::OK))
      << "no error code at all is the unknown error";
}

TEST_F(
    FilesystemUtilTest,
    FreeSpaceAnswersForADirectoryAndFollowsTheTestValue) // [FilesystemUtilTests.md#FreeSpaceAnswersForADirectoryAndFollowsTheTestValue]
{
  const std::optional<uint64_t> real = fsu::free_space(root_);
  fsu::set_free_space_for_test(4711);
  const std::optional<uint64_t> told = fsu::free_space(root_);
  fsu::set_free_space_for_test(std::nullopt);

  ASSERT_TRUE(real.has_value());
  EXPECT_GT(*real, 0u);
  EXPECT_EQ(told, 4711u);
  EXPECT_FALSE(fsu::free_space(root_ / "missing" / "deeper").has_value())
      << "no answer is not zero bytes";
  EXPECT_NE(fsu::free_space(root_), 4711u) << "the test value is gone again";
}

TEST_F(
    FilesystemUtilTest,
    PermissionsRefusalSetsTheRightsOrSaysWhyNot) // [FilesystemUtilTests.md#PermissionsRefusalSetsTheRightsOrSaysWhyNot]
{
  const fs::path file = create_file("rights.txt", "content");
  const fs::perms read_only =
      fs::perms::owner_read | fs::perms::group_read | fs::perms::others_read;

  EXPECT_EQ(fsu::permissions_refusal(file.wstring(), read_only),
            fsu::FileInfoResult::OK);
  EXPECT_EQ(fs::status(file).permissions() & fs::perms::owner_write,
            fs::perms::none);
  EXPECT_EQ(
      fsu::permissions_refusal((root_ / "missing.txt").wstring(), read_only),
      fsu::FileInfoResult::FileNotExist);
  fs::permissions(file, fs::perms::owner_write, fs::perm_options::add);
}

TEST_F(
    FilesystemUtilTest,
    PermissionsErrorForTestRefusesWithoutTouchingTheFile) // [FilesystemUtilTests.md#PermissionsErrorForTestRefusesWithoutTouchingTheFile]
{
  const fs::path file = create_file("rights.txt", "content");
  const fs::perms before = fs::status(file).permissions();

  fsu::set_permissions_error_for_test(
      std::make_error_code(std::errc::invalid_argument));
  const fsu::FileInfoResult refused =
      fsu::permissions_refusal(file.wstring(), fs::perms::owner_read);
  fsu::set_permissions_error_for_test(
      std::make_error_code(std::errc::permission_denied));
  const fsu::FileInfoResult denied =
      fsu::permissions_refusal(file.wstring(), fs::perms::owner_read);
  fsu::set_permissions_error_for_test(
      std::make_error_code(std::errc::not_supported));
  const fsu::FileInfoResult unsupported =
      fsu::permissions_refusal(file.wstring(), fs::perms::owner_read);
  fsu::set_permissions_error_for_test(std::nullopt);

  EXPECT_EQ(refused, fsu::FileInfoResult::CannotSetFileAttributes);
  EXPECT_EQ(denied, fsu::FileInfoResult::PermissionDenied)
      << "a reason the system names is kept";
  EXPECT_EQ(unsupported, fsu::FileInfoResult::OK)
      << "a file system without rights has none to lose";
  EXPECT_EQ(fs::status(file).permissions(), before);
}

TEST(
    FilesystemUtilTests,
    ANameALengthASizeAndADeviceAreReasonsOfTheirOwn) // [FilesystemUtilTests.md#ANameALengthASizeAndADeviceAreReasonsOfTheirOwn]
{
  using fsu::FileInfoResult;
  const std::pair<std::errc, FileInfoResult> named[] = {
      {std::errc::illegal_byte_sequence, FileInfoResult::InvalidFileName},
      {std::errc::filename_too_long, FileInfoResult::PathTooLong},
      {std::errc::file_too_large, FileInfoResult::FileTooLarge},
      {std::errc::io_error, FileInfoResult::DeviceError}};
  for (const auto &[error, reason] : named) {
    EXPECT_EQ(fsu::reason_for_failure(std::make_error_code(error)), reason)
        << static_cast<int>(error);
    EXPECT_EQ(fsu::reason_for_write_failure(std::make_error_code(error)),
              reason)
        << "a reason the system names is the same for a write";
  }
#ifdef WIN32
  EXPECT_EQ(
      fsu::reason_for_failure(std::error_code(123, std::system_category())),
      FileInfoResult::InvalidFileName)
      << "ERROR_INVALID_NAME";
  EXPECT_EQ(
      fsu::reason_for_failure(std::error_code(206, std::system_category())),
      FileInfoResult::PathTooLong)
      << "ERROR_FILENAME_EXCED_RANGE";
  EXPECT_EQ(
      fsu::reason_for_failure(std::error_code(223, std::system_category())),
      FileInfoResult::FileTooLarge)
      << "ERROR_FILE_TOO_LARGE";
  EXPECT_EQ(
      fsu::reason_for_failure(std::error_code(23, std::system_category())),
      FileInfoResult::DeviceError)
      << "ERROR_CRC";
  EXPECT_EQ(
      fsu::reason_for_failure(std::error_code(1117, std::system_category())),
      FileInfoResult::DeviceError)
      << "ERROR_IO_DEVICE";
#endif
  EXPECT_NE(
      fsu::reason_for_failure(std::make_error_code(std::errc::file_too_large)),
      FileInfoResult::DiskFull)
      << "making room does not help a file the place cannot hold";
}

TEST(
    FilesystemUtilTests,
    AnInvalidArgumentAtCreationIsTheNameIfNotEveryFileSystemTakesIt) // [FilesystemUtilTests.md#AnInvalidArgumentAtCreationIsTheNameIfNotEveryFileSystemTakesIt]
{
  using fsu::FileInfoResult;
  const std::error_code invalid =
      std::make_error_code(std::errc::invalid_argument);
  for (const char *name :
       {"a:b.txt", "was?.txt", "stern*.txt", "a|b", "a<b", "a>b", "zitat\".txt",
        "zeile\numbruch", "punkt.", "leer "})
    EXPECT_EQ(
        fsu::reason_for_create_failure(invalid, std::string("/ziel/") + name),
        FileInfoResult::InvalidFileName)
        << name; // [FilesystemUtilTests.md#drive-like-name]
#ifdef _UNIX
  EXPECT_EQ(fsu::reason_for_create_failure(invalid, "/ziel/back\\slash"),
            FileInfoResult::InvalidFileName)
      << "a separator elsewhere, a character of the name here";
#endif
  EXPECT_EQ(fsu::reason_for_create_failure(invalid, "/ziel/brief.txt"),
            FileInfoResult::ErrorWriteFileInfo)
      << "a name every file system takes is not the cause";
  EXPECT_EQ(fsu::reason_for_create_failure(invalid, "/zi:el/brief.txt"),
            FileInfoResult::ErrorWriteFileInfo)
      << "the directory was there already, only the last name is new";
  EXPECT_EQ(
      fsu::reason_for_create_failure(
          std::make_error_code(std::errc::permission_denied), "/ziel/a:b.txt"),
      FileInfoResult::PermissionDenied)
      << "a reason the system names is kept";
  EXPECT_EQ(fsu::reason_for_create_failure(
                std::make_error_code(std::errc::filename_too_long),
                "/ziel/brief.txt"),
            FileInfoResult::PathTooLong);
}

#ifdef _UNIX
TEST_F(
    FilesystemUtilTest,
    ADirectoryWhoseNameIsTooLongIsRefusedForItsLength) // [FilesystemUtilTests.md#ADirectoryWhoseNameIsTooLongIsRefusedForItsLength]
{
  const long longest = pathconf(root_.c_str(), _PC_NAME_MAX);
  ASSERT_GT(longest, 0);
  const fs::path too_long =
      root_ / std::string(static_cast<std::size_t>(longest) + 1, 'a');
  std::error_code ec;

  EXPECT_EQ(fsu::create_directory_refusal(too_long, ec),
            fsu::FileInfoResult::PathTooLong);
  EXPECT_FALSE(fs::exists(too_long, ec));
}
#endif

TEST(
    FilesystemUtilTests,
    EveryFileInfoResultHasItsOwnMessage) // [FilesystemUtilTests.md#EveryFileInfoResultHasItsOwnMessage]
{
  using fsu::FileInfoResult;
  const int unknown = static_cast<int>(FileInfoResult::UnknownError);
  std::set<std::wstring> messages;

  for (int value = static_cast<int>(FileInfoResult::OK) + 1; value < unknown;
       ++value)
    messages.insert(
        fsu::make_error_message(static_cast<FileInfoResult>(value)));

  EXPECT_EQ(messages.size(), static_cast<std::size_t>(unknown - 1))
      << "zwei Gruende teilen sich einen Text, oder einer hat keinen";
  EXPECT_FALSE(
      messages.contains(fsu::make_error_message(FileInfoResult::UnknownError)))
      << "no failure may share the text of the unknown error";
  EXPECT_EQ(fsu::make_error_message(FileInfoResult::OK),
            fsu::make_error_message(FileInfoResult::UnknownError));
  EXPECT_FALSE(messages.contains(L""));
}

TEST_F(FilesystemUtilTest, TouchMovesTheWriteTimeToNow)
{
  const fs::path pathname = create_file("data.txt", "content");
  fs::last_write_time(pathname, file_time::to_file_time(1000));
  const fs::file_time_type before =
      fs::file_time_type::clock::now() -
      std::chrono::seconds(
          2); // [FilesystemUtilTests.md#TouchMovesTheWriteTimeToNow]

  EXPECT_TRUE(fsu::touch(pathname.wstring()));

  EXPECT_TRUE(file_time::greater(fs::last_write_time(pathname), before));
}

TEST_F(FilesystemUtilTest, TouchDoesNotCreateAMissingFile)
{
  const fs::path missing = root_ / "missing.txt";

  EXPECT_FALSE(fsu::touch(missing.wstring()));

  EXPECT_FALSE(fs::exists(missing));
}

TEST(FilesystemUtilTests, HomeDirFollowsTheEnvironment)
{
#ifdef _WIN32
  ScopedEnv profile("USERPROFILE", R"(C:\afx_fake_home)");

  EXPECT_EQ(fsu::home_dir(), R"(C:\afx_fake_home)");
#else
  ScopedEnv home("HOME", "/tmp/afx_fake_home");

  EXPECT_EQ(fsu::home_dir(), "/tmp/afx_fake_home");
#endif
}

#ifndef _WIN32
TEST(
    FilesystemUtilTests,
    HomeDirFallsBackToThePasswordDatabase) // [FilesystemUtilTests.md#HomeDirFallsBackToThePasswordDatabase]
{
  ScopedEnv home("HOME", nullptr);

  EXPECT_FALSE(fsu::home_dir().empty());
}

TEST_F(
    FilesystemUtilTest,
    MountRootOfAMissingPathIsThatOfItsExistingParent) // [FilesystemUtilTests.md#MountRootOfAMissingPathIsThatOfItsExistingParent]
{
  const auto existing = fsu::get_mount_root(root_);
  const auto missing = fsu::get_mount_root(root_ / "not" / "yet" / "there");

  ASSERT_TRUE(existing);
  ASSERT_TRUE(missing);
  EXPECT_EQ(*missing, *existing);
  EXPECT_TRUE(fs::exists(*existing));
}

TEST(FilesystemUtilTests, MountRootOfTheRootIsTheRoot)
{
  EXPECT_EQ(fsu::get_mount_root("/"), fs::path("/"));
}
#endif

#ifdef __linux__
TEST(
    FilesystemUtilTests,
    ProcIsAMountPointOfItsOwn) // [FilesystemUtilTests.md#ProcIsAMountPointOfItsOwn]
{
  EXPECT_EQ(fsu::get_mount_root("/proc/self"), fs::path("/proc"));
  EXPECT_EQ(fsu::is_mountpoint("/proc/self"), fs::path("/proc"));
  EXPECT_EQ(fsu::is_mountpoint("/proc"), fs::path("/proc"));
}

TEST(FilesystemUtilTests, TheRootIsNeverReportedAsMountPoint)
{
  EXPECT_FALSE(fsu::is_mountpoint("/"));
}

TEST(
    FilesystemUtilTests,
    ASiblingWithTheSamePrefixIsNotCovered) // [FilesystemUtilTests.md#ASiblingWithTheSamePrefixIsNotCovered]
{
  EXPECT_NE(fsu::is_mountpoint("/procfoo"), fs::path("/proc"));
}
#endif

} // namespace

TEST(
    FilesystemUtilTests,
    PlainEntryNameRefusesSeparatorsAndDotEntries) // [FilesystemUtilTests.md#PlainEntryNameRefusesSeparatorsAndDotEntries]
{
  EXPECT_TRUE(fsu::plain_entry_name("photo.jpg"));
  EXPECT_TRUE(fsu::plain_entry_name("..hidden"));
  EXPECT_TRUE(fsu::plain_entry_name("Umlaut \xc3\xa4.txt"));
  EXPECT_FALSE(fsu::plain_entry_name(""));
  EXPECT_FALSE(fsu::plain_entry_name("."));
  EXPECT_FALSE(fsu::plain_entry_name(".."));
  EXPECT_FALSE(fsu::plain_entry_name("../../.ssh/authorized_keys"));
  EXPECT_FALSE(fsu::plain_entry_name("a/b"));
  EXPECT_FALSE(fsu::plain_entry_name("..\\..\\x"));
  EXPECT_FALSE(fsu::plain_entry_name(std::string_view("a\0b", 3)));
}

namespace {
constexpr size_t COMPARE_BLOCK = 4096; // [FilesystemUtilTests.md#COMPARE_BLOCK]
}

TEST_F(FilesystemUtilTest, FilesEqualComparesContent)
{
  const fs::path original = create_file("a.bin", "content");
  const fs::path copy = create_file("b.bin", "content");
  const fs::path changed = create_file("c.bin", "c0ntent");

  EXPECT_TRUE(fsu::files_equal(original.wstring(), copy.wstring()));
  EXPECT_FALSE(fsu::files_equal(original.wstring(), changed.wstring()));
}

TEST_F(
    FilesystemUtilTest,
    FilesEqualSeesADifferenceBehindTheFirstBlock) // [FilesystemUtilTests.md#COMPARE_BLOCK]
{
  const std::string content(3 * COMPARE_BLOCK, 'x');
  const fs::path original = create_file("a.bin", content);
  const fs::path copy = create_file("b.bin", content);
  const fs::path changed =
      create_file("c.bin", content.substr(0, content.size() - 1) + 'y');
  const fs::path longer = create_file("d.bin", content + 'x');

  EXPECT_TRUE(fsu::files_equal(original.wstring(), copy.wstring()));
  EXPECT_FALSE(fsu::files_equal(original.wstring(), changed.wstring()));
  EXPECT_FALSE(fsu::files_equal(original.wstring(), longer.wstring()));
  EXPECT_FALSE(fsu::files_equal(longer.wstring(), original.wstring()));
}

TEST_F(FilesystemUtilTest, FilesEqualTreatsEmptyFilesAsEqual)
{
  const fs::path first = create_file("a.bin", "");
  const fs::path second = create_file("b.bin", "");

  EXPECT_TRUE(fsu::files_equal(first.wstring(), second.wstring()));
}

TEST_F(FilesystemUtilTest, FilesEqualFailsForAMissingFile)
{
  const fs::path existing = create_file("a.bin", "content");
  const std::wstring missing = (root_ / "missing.bin").wstring();

  EXPECT_FALSE(fsu::files_equal(existing.wstring(), missing));
  EXPECT_FALSE(fsu::files_equal(missing, existing.wstring()));
  EXPECT_FALSE(fsu::files_equal(missing, missing));
}

TEST_F(FilesystemUtilTest, RenameFileMovesTheContent)
{
  const fs::path old_name = create_file("old.txt", "content");
  const fs::path new_name = root_ / "new.txt";

  EXPECT_TRUE(fsu::rename_file(old_name.wstring(), new_name.wstring()));

  EXPECT_FALSE(fs::exists(old_name));
  EXPECT_EQ(fs::file_size(new_name), 7u);
}

TEST_F(FilesystemUtilTest, RenameFileFailsForAMissingSource)
{
  const fs::path new_name = root_ / "new.txt";

  EXPECT_FALSE(
      fsu::rename_file((root_ / "missing.txt").wstring(), new_name.wstring()));

  EXPECT_FALSE(fs::exists(new_name));
}

TEST_F(FilesystemUtilTest, RemoveFileDeletesAnExistingFile)
{
  const fs::path pathname = create_file("data.txt", "content");

  EXPECT_TRUE(fsu::remove_file(pathname.wstring()));

  EXPECT_FALSE(fs::exists(pathname));
}

TEST_F(
    FilesystemUtilTest,
    RemoveFileFailsForANonEmptyDirectory) // [FilesystemUtilTests.md#RemoveFileFailsForANonEmptyDirectory]
{
  create_file("data.txt", "content");

  EXPECT_FALSE(fsu::remove_file(root_.wstring()));

  EXPECT_TRUE(fs::exists(root_ / "data.txt"));
}

TEST_F(FilesystemUtilTest, SetLastWriteTimeIsReadBackUnchanged)
{
  const fs::path pathname = create_file("data.txt", "content");
  const fs::file_time_type modify_time = file_time::to_file_time(1700000000);

  EXPECT_TRUE(fsu::set_last_write_time(pathname.wstring(), modify_time));

  EXPECT_TRUE(file_time::equal(fs::last_write_time(pathname), modify_time));
}

TEST_F(FilesystemUtilTest, SetLastWriteTimeFailsForAMissingFile)
{
  EXPECT_FALSE(fsu::set_last_write_time((root_ / "missing.txt").wstring(),
                                        file_time::to_file_time(0)));
}

TEST_F(FilesystemUtilTest, DriveExistsFollowsTheDirectory)
{
  EXPECT_TRUE(fsu::drive_exists(root_.wstring()));
  EXPECT_FALSE(fsu::drive_exists((root_ / "missing").wstring()));
}

#ifdef __linux__
TEST(
    FilesystemUtilTests,
    WriteUtf8FileThrowsWhenAShortTextDoesNotReachTheDisk) // [FilesystemUtilTests.md#WriteUtf8FileThrowsWhenAShortTextDoesNotReachTheDisk]
{
  EXPECT_THROW(fsu::write_utf8_file("/dev/full", L"kurz"), std::exception)
      << "ein kurzer Text scheitert erst beim Schliessen";
  EXPECT_THROW(fsu::write_utf8_file("/dev/full", std::wstring(100000, L'x')),
               std::exception);
  EXPECT_FALSE(fsu::write_private_file("/dev/full", "kurz"));
}

TEST(
    FilesystemUtilTests,
    FreeSpaceOfADriveWithoutASizeIsNoAnswer) // [FilesystemUtilTests.md#FreeSpaceOfADriveWithoutASizeIsNoAnswer]
{
  EXPECT_FALSE(fsu::free_space("/proc").has_value())
      << "0 von 0 Bytes frei heisst: das Laufwerk sagt es nicht";
  EXPECT_TRUE(
      fsu::free_space(std::filesystem::temp_directory_path()).has_value());
}
#endif

TEST(
    FilesystemUtilTests,
    WriteUtf8FileWritesTheBytesAndThrowsWhereItCannotWrite) // [FilesystemUtilTests.md#WriteUtf8FileWritesTheBytesAndThrowsWhereItCannotWrite]
{
  const fs::path file =
      fs::temp_directory_path() /
      ("afx_utf8_" + std::to_string(system_info::current_pid()) + ".txt");

  fsu::write_utf8_file(file, L"Grüße");

  std::ifstream in(file, std::ios::binary);
  const std::string bytes((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
  in.close(); // Windows refuses to remove an open file
  EXPECT_EQ(bytes, "Gr\xC3\xBC\xC3\x9F"
                   "e");
  fs::remove(file);
  EXPECT_THROW(fsu::write_utf8_file(file / "unter" / "x.txt", L"x"),
               std::exception);
}

TEST(FilesystemUtilTests, ReadUtf8FileReadsTheTextAndThrowsWhereThereIsNoFile)
{
  const fs::path file =
      fs::temp_directory_path() /
      ("afx_utf8_read_" + std::to_string(system_info::current_pid()) + ".txt");
  fsu::write_utf8_file(file, L"Grüße\nzweite Zeile");

  EXPECT_EQ(fsu::read_utf8_file(file), L"Grüße\nzweite Zeile");

  fs::remove(file);
  EXPECT_THROW(std::ignore = fsu::read_utf8_file(file), std::ios_base::failure);
}

#ifdef _UNIX
TEST(
    FilesystemUtilTests,
    VolumeExistsLooksForTheVolumeInTheMountTable) // [FilesystemUtilTests.md#VolumeExistsLooksForTheVolumeInTheMountTable]
{
#ifdef _MACOS
  EXPECT_TRUE(fsu::volume_exists(L"", L"/dev"));
#else
  EXPECT_TRUE(fsu::volume_exists(L"", L"/proc"));
#endif
  EXPECT_FALSE(fsu::volume_exists(L"", L"afx-no-such-volume"));
}
#endif

TEST_F(
    FilesystemUtilTest,
    WritePrivateFileIsOwnerOnlyFromTheStart) // [FilesystemUtilTests.md#WritePrivateFileIsOwnerOnlyFromTheStart]
{
  const fs::path secret = root_ / "secret.key";
  const fs::path wide = create_file("wide.key", "old");
  fs::permissions(wide, fs::perms::owner_all | fs::perms::group_read |
                            fs::perms::others_read);

  ASSERT_TRUE(fsu::write_private_file(secret, std::string_view("k\0y", 3)));
  ASSERT_TRUE(fsu::write_private_file(wide, "new"));

  std::ifstream in(secret, std::ios::binary);
  const std::string bytes((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
  EXPECT_EQ(bytes, std::string("k\0y", 3));
#ifndef _WIN32
  EXPECT_EQ(fs::status(secret).permissions(),
            fs::perms::owner_read | fs::perms::owner_write);
  EXPECT_EQ(fs::status(wide).permissions(),
            fs::perms::owner_read | fs::perms::owner_write);
#endif
  EXPECT_FALSE(fsu::write_private_file(root_ / "missing" / "secret.key", "x"));
}

TEST(
    FilesystemUtilTests,
    RemoveFileReturnsWhetherSomethingWasActuallyRemoved) // [FilesystemUtilTests.md#RemoveFileReturnsWhetherSomethingWasActuallyRemoved]
{
  const std::wstring non_existent =
      L"/nonexistent_afx_dir/nonexistent_afx_file.txt";
  EXPECT_FALSE(fsu::remove_file(non_existent, LogLevel::None));
}

TEST_F(
    FilesystemUtilTest,
    RemoveRefusalRemovesTheFileOrSaysWhyNot) // [FilesystemUtilTests.md#RemoveRefusalRemovesTheFileOrSaysWhyNot]
{
  const fs::path file = root_ / "locked" / "data.txt";
  fs::create_directories(file.parent_path());
  std::ofstream(file) << "x";

  EXPECT_EQ(fsu::remove_refusal((root_ / "gone.txt").wstring()),
            fsu::FileInfoResult::FileNotExist);
#ifndef _WIN32
  if (geteuid() != 0) {
    fs::permissions(file.parent_path(),
                    fs::perms::owner_read | fs::perms::owner_exec);
    EXPECT_EQ(fsu::remove_refusal(file.wstring()),
              fsu::FileInfoResult::PermissionDenied);
    fs::permissions(file.parent_path(), fs::perms::owner_all);
    EXPECT_TRUE(fs::exists(file));
  }
#endif
  EXPECT_EQ(fsu::remove_refusal(file.wstring()), fsu::FileInfoResult::OK);
  EXPECT_FALSE(fs::exists(file));
}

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
module;
#include <string>
export module utilities.filesystem_util:file_comparison;

export namespace Utilities {

namespace FilesystemUtil {
enum class FileInfoResult {
  OK,
  FileNotExist,
  DirectoryNotExist,
  DriveNotMounted,
  CannotReadFileAttributes,
  CannotSetFileAttributes,
  PermissionDenied,
  FileLocked,
  InvalidFileTime,
  ErrorReadFileInfo,
  ErrorWriteFileInfo,
  CannotCreateDirectory,
  DiskFull,
  ReadOnlyFilesystem,
  LinksNotSupported,
  ServerUnreachable,
  InvalidFileType,
  SymbolicLinkError,
  RecycleBinFull,
  NetworkUnavailable,
  ConnectionLost,
  ConnectionTimeout,
  ServerUnavailable,
  AuthenticationFailed,
  AccessTokenExpired,
  RemoteStorageFull,
  SourceFileChanged,
  TargetFileChanged,
  FileConflict,         // different changes to the source and destination
  FileSizeMismatch,     // file sizes do not match after copying
  ChecksumMismatch,     // contents do not match after copying
  UnsupportedOperation, // this operation is not supported by the file system
  ServerNotTrusted, // the server showed a host key or certificate that was not accepted
  InvalidFileName, // the place does not take a file of this name
  PathTooLong,
  FileTooLarge, // larger than a single file may be there, however much room is left
  DeviceError, // the drive itself failed to read or write
  UnknownError
}; // [FileComparisonUtil.md#FileInfoResult]

struct ContentComparison { // [FileComparisonUtil.md#ContentComparison]
  bool equal = false;
  FileInfoResult refusal = FileInfoResult::OK;
  std::wstring refused_file;
};

ContentComparison compare_content(
    const std::wstring &input1,
    const std::wstring &input2); // [FilesystemUtil.md#compare_content]
[[nodiscard]] bool files_equal(const std::wstring &input1,
                               const std::wstring &input2);

} // namespace FilesystemUtil

} // namespace Utilities

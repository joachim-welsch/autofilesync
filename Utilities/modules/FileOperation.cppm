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
#include <cstdio>
#include <expected>
#include <memory>
#include <system_error>
export module utilities.file_operation;

export namespace Utilities {

namespace FilesystemUtil {
struct FileClose { // [FileOperation.md#FilePtr]
  void operator()(FILE *file) const { std::fclose(file); }
};
using FilePtr = std::unique_ptr<FILE, FileClose>;

std::error_code last_stream_error(); // [FilesystemUtil.md#last_stream_error]
[[nodiscard]] std::expected<FilePtr, std::error_code> open_for_reading(
    const std::wstring &name); // [FileOperation.md#open_for_reading]
} // namespace FilesystemUtil
} // namespace Utilities

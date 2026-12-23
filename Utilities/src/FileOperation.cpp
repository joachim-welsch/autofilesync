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
#include <expected>
#include <string>
#include <cstdio>
#include <memory>
#include <system_error>
module utilities.file_operation;
import utilities.str_util;

namespace Utilities {
using std::wstring;
using util::wstring_to_string;

namespace FilesystemUtil {

std::error_code last_stream_error() // [FilesystemUtil.md#last_stream_error]
{
#ifdef WIN32
  return std::error_code(static_cast<int>(_doserrno), std::system_category());
#else
  return std::error_code(errno, std::generic_category());
#endif
}

std::expected<FilePtr, std::error_code> open_for_reading(const wstring &name)
{
  FILE *file = nullptr;
#ifdef WIN32
  _wfopen_s(&file, name.c_str(), L"rb");
#else
  file = std::fopen(wstring_to_string(name).c_str(), "rb");
#endif
  if (file == nullptr)
    return std::unexpected(last_stream_error());
  return FilePtr(file, std::fclose);
}

} // namespace FilesystemUtil
} // namespace Utilities

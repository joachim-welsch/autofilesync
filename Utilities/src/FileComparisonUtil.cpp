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
#include <span>
#include <array>
#include <algorithm>
#include <expected>
#include <string>
#include <cstdio>
#include <system_error>
module utilities.filesystem_util;
import utilities.logging;
import utilities.file_operation;

namespace Utilities {

using std::wstring;

namespace FilesystemUtil {

namespace {

bool same_block(FILE *file1, FILE *file2)
{
  constexpr size_t BLOCK_BYTES = 4096;
  std::array<char, BLOCK_BYTES> block1, block2;
  const size_t read1 = std::fread(block1.data(), 1, block1.size(), file1);
  const size_t read2 = std::fread(block2.data(), 1, block2.size(), file2);
  return std::ranges::equal(std::span(block1).first(read1),
                            std::span(block2).first(read2));
}
} // namespace

ContentComparison compare_content(
    const wstring &input1,
    const wstring &input2) // [FileComparisonUtil.md#compare_content]
{
  const auto opened1 = open_for_reading(input1);
  const auto opened2 = open_for_reading(input2);
  if (!opened1)
    return {false, reason_for_failure(opened1.error()), input1};
  if (!opened2)
    return {false, reason_for_failure(opened2.error()), input2};
  const FilePtr &f1 = *opened1;
  const FilePtr &f2 = *opened2;
  bool same = true;
  while (same && !(std::feof(f1.get()) && std::feof(f2.get())))
    same = same_block(f1.get(), f2.get());
  if (std::ferror(f1.get()) || std::ferror(f2.get()))
    return {false, reason_for_failure(last_stream_error()),
            std::ferror(f1.get()) ? input1 : input2};
  return {same, FileInfoResult::OK, {}};
}

bool files_equal(const wstring &input1, const wstring &input2)
{
  return compare_content(input1, input2).equal;
}

} // namespace FilesystemUtil
} // namespace Utilities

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
#pragma once

#include <string>
#include "TestPaths.h"

namespace SyncTreeTests {
const std::wstring SOURCE_PATH = TestPaths::in_scratch(
    L"tree_source/"); // [SyncTreeTests.md#source-in-scratch]
const std::wstring TARGET_PATH = TestPaths::in_scratch(L"tree");
const std::wstring RESOURCE_PATH = TestPaths::in_repo(L"test/tree/source/");
const std::wstring COUNT_TEST_SOURCE_PATH = TestPaths::in_scratch(L"tree/src/");
const std::wstring COUNT_TEST_TARGET_PATH = TestPaths::in_scratch(L"tree/dest");
} // namespace SyncTreeTests

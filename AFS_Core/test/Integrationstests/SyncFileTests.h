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

namespace SyncFileTests
{
    const std::wstring SOURCE_FILENAME = L"test1.txt";
    const std::wstring LARGER_SOURCE_FILENAME = L"test1_larger.txt";
    const std::wstring TARGET_FILE = L"test1.txt";
    const std::wstring RESOURCE_PATH = TestPaths::in_repo(L"test/resources/files/");
    const std::wstring SOURCE_PATH = TestPaths::in_scratch(L"source/");
    const std::wstring TARGET_DIR = TestPaths::in_scratch(L"dest/");
    const std::wstring TARGET_PATH_NAME = TARGET_DIR + TARGET_FILE;
    const std::wstring LARGER_TARGET_PATH_NAME = TARGET_DIR + LARGER_SOURCE_FILENAME;

    const std::wstring RESOURCE_PATH_NAME = RESOURCE_PATH + SOURCE_FILENAME;
    const std::wstring LARGER_RESOURCE_PATH_NAME = RESOURCE_PATH + LARGER_SOURCE_FILENAME;
    const std::wstring SOURCE_PATH_NAME = SOURCE_PATH + SOURCE_FILENAME;
    const std::wstring LARGER_SOURCE_PATH_NAME = SOURCE_PATH + LARGER_SOURCE_FILENAME;

}


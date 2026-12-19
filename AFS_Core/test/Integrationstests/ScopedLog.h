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
#include <filesystem>
#include <UtilitiesConfig.h>
#include <cstdint>
#include <string>
#include <mutex>
#include <chrono>
#include <map>
#include <memory>
#include <utility>
#include <vector>
#include <fstream>
import utilities.logging;

namespace tu {

class ScopedLog {  // [ScopedLog.md#ScopedLog]
    std::filesystem::path path_;
    std::wstring previous_path_ = Utilities::Logging::instance().get_log_file_path_name();
    Utilities::LogLevel previous_level_ = Utilities::Logging::instance().get_log_level();
public:
    explicit ScopedLog(std::filesystem::path path, Utilities::LogLevel level = Utilities::LogLevel::Info): path_(std::move(path))
    {
        std::filesystem::remove(path_);
        Utilities::Logging::instance().set_log_file_path_name(path_.wstring());
        Utilities::Logging::instance().set_log_level(level);
    }
    ScopedLog(const ScopedLog&) = delete;
    ScopedLog& operator=(const ScopedLog&) = delete;
    ~ScopedLog()
    {
        Utilities::Logging::instance().set_log_level(previous_level_);
        Utilities::Logging::instance().set_log_file_path_name(previous_path_);
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }
    const std::filesystem::path& path() const { return path_; }
};

} // namespace tu

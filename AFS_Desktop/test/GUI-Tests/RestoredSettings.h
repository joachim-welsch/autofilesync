/*
 * Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of AFS_Desktop, the desktop program of AutoFileSync.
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
#include <system_error>
#include <string_view>
#include <optional>
#include <set>
#include <stdint.h>
#include <ctime>
#include <boost/property_tree/ptree_fwd.hpp>
import afs_core.config;
import afs_core.settings;
import utilities.recycle_bin;

namespace guitest {

class RestoredSettings { // [RestoredSettings.md#RestoredSettings]
public:
  RestoredSettings()
      : settings_(AFS_Core::Config::instance().settings()),
        bin_path_(Utilities::RecycleBin::instance().bin_path())
  {
  }
  ~RestoredSettings()
  {
    AFS_Core::Config::instance().settings() = settings_;
    Utilities::RecycleBin::instance().bin_path(bin_path_);
  }
  RestoredSettings(const RestoredSettings &) = delete;
  RestoredSettings &operator=(const RestoredSettings &) = delete;

private:
  AFS_Core::Settings settings_;
  std::filesystem::path bin_path_;
};

} // namespace guitest

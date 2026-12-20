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
#include <cstdint>
#include <string>
#include <chrono>
#include <set>
#include <vector>
#include <memory>
#include <optional>
#include <stdint.h>
#include <ctime>
#include <fstream>
#include <map>
#include <mutex>
#include <filesystem>
#include <boost/property_tree/ptree_fwd.hpp>
import afs_core.config;

namespace tu {
class ScopedDeleteMode { // [ScopedDeleteMode.md#ScopedDeleteMode]
  const AFS_Core::DeleteMode previous_ =
      AFS_Core::Config::instance().settings().delete_mode();

public:
  explicit ScopedDeleteMode(AFS_Core::DeleteMode mode)
  {
    AFS_Core::Config::instance().settings().delete_mode(mode);
  }
  ~ScopedDeleteMode()
  {
    AFS_Core::Config::instance().settings().delete_mode(previous_);
  }
  ScopedDeleteMode(const ScopedDeleteMode &) = delete;
  ScopedDeleteMode &operator=(const ScopedDeleteMode &) = delete;
};
} // namespace tu

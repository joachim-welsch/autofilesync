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
#include <optional>

namespace guitest {

class GuiTestSandbox { // [GuiTestSandbox.md#GuiTestSandbox]
public:
  static std::optional<int>
  run_in_own_process(char **argv); // [GuiTestSandbox.md#own-process]
  static void create();
  static void
  reset_source_and_target(); // [GuiTestSandbox.md#reset_source_and_target]
  static void isolate_preferences(); // [GuiTestSandbox.md#isolate_preferences]
  static void remove();
  static const std::filesystem::path &root();
  static const std::filesystem::path &
  developer_home(); // [GuiTestSandbox.md#developer_home]
  static std::filesystem::path config_file();
  static std::filesystem::path source_dir();
  static std::filesystem::path target_dir();
};

} // namespace guitest

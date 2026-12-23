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
#include <optional>
#include <UtilitiesConfig.h>
#include <fstream>
#include <chrono>
export module utilities.log_cut;
export import utilities.logging;

export namespace Utilities {

class LogCut {
  using TimePoint = std::chrono::system_clock::time_point;

  Logging &log_;
  TimePoint now_;
  std::ifstream is_;
  std::ofstream os_;

  bool open_files();
  void close_files();
  void cut();
  std::optional<TimePoint> time_of_line(const std::string &line);

public:
  LogCut();
  void operator()();
};

class DailyLogCut { // [LogCut.md#DailyLogCut]
  using TimePoint = std::chrono::system_clock::time_point;

  TimePoint next_cut_ = (TimePoint::min)();

public:
  void operator()(TimePoint now = std::chrono::system_clock::now());
};

} // namespace Utilities

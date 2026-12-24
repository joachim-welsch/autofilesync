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
#pragma once
#include <UtilitiesConfig.h>
#include <array>
#include <clocale>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
import utilities.translation;

namespace tu {

class ScopedLocale { // [ScopedLocale.md#ScopedLocale]
  static constexpr std::array FALLBACKS{"de_DE.UTF-8", "de_DE",
                                        "de"}; // [ScopedLocale.md#FALLBACKS]
  const std::string previous_ = std::setlocale(LC_ALL, nullptr);

public:
  ScopedLocale() { Utilities::translation::init_locale(FALLBACKS); }
  ScopedLocale(const ScopedLocale &) = delete;
  ScopedLocale &operator=(const ScopedLocale &) = delete;
  ~ScopedLocale() { std::setlocale(LC_ALL, previous_.c_str()); }
  static bool translates() // [ScopedLocale.md#translates]
  {
#ifdef LC_MESSAGES
    return std::string(std::setlocale(LC_MESSAGES, nullptr)) != "C";
#else
    return true;
#endif
  }
};

} // namespace tu

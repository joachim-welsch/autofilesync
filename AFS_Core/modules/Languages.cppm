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
module;
#include <array>
#include <UtilitiesConfig.h>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
export module afs_core.languages;
export import utilities.translation;

export namespace AFS_Core {

namespace languages { // [Languages.md#languages]
inline constexpr std::array DEFAULT_LOCALES{
    "de_DE.UTF-8", "de_DE", "de"}; // [Languages.md#DEFAULT_LOCALES]
inline constexpr std::array<translation::Language, 7> LANGUAGES{
    {// [Languages.md#LANGUAGES]
     {"de", "Deutsch"},
     {"en", "English"},
     {"es", "Español"},
     {"fr", "Français"},
     {"it", "Italiano"},
     {"pl", "Polski"},
     {"uk", "Українська"}}};
} // namespace languages

} // namespace AFS_Core

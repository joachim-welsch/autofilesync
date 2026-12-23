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
#include <UtilitiesConfig.h>

#ifdef _WIN32
#include <string>
#endif
export module afs_core.user_object;

#ifdef _WIN32
export namespace AFS_Core {

namespace userobject { // [UserObject.md#userobject]

void *create_event(const std::wstring &name); // [UserObject.md#create_event]
[[nodiscard]] bool
event_exists(const std::wstring &name);        // [UserObject.md#event_exists]
void *acquire_mutex(const std::wstring &name); // [UserObject.md#acquire_mutex]

} // namespace userobject

} // namespace AFS_Core
#endif

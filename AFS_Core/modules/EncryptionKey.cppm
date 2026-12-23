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
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
export module afs_core.encryption_key;

export namespace AFS_Core {

namespace encryption_key {              // [EncryptionKey.md#encryption_key]
std::filesystem::path identity_file();  // [EncryptionKey.md#identity_file]
std::vector<std::string> identities();  // [EncryptionKey.md#identities]
std::optional<std::string> identity();  // [EncryptionKey.md#identity]
std::optional<std::string> recipient(); // [EncryptionKey.md#recipient]
[[nodiscard]] bool create();            // [EncryptionKey.md#create]
[[nodiscard]] bool
adopt(const std::string &identity); // [EncryptionKey.md#adopt]
} // namespace encryption_key

} // namespace AFS_Core

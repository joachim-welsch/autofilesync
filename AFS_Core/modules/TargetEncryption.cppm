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
export module afs_core.target_encryption;
export import afs_core.age;
export import afs_core.sync_item;

export namespace AFS_Core {

namespace target_encryption { // [TargetEncryption.md#target_encryption]
std::optional<std::wstring>
refusal(const SyncItem &item); // [TargetEncryption.md#refusal]
age::Result encrypt_file(
    const std::filesystem::path &plain, const std::filesystem::path &encrypted,
    const age::Progress &progress = {}); // [TargetEncryption.md#encrypt_file]
age::Result decrypt_file(
    const std::filesystem::path &encrypted, const std::filesystem::path &plain,
    const age::Progress &progress = {}); // [TargetEncryption.md#decrypt_file]
[[nodiscard]] bool encrypted_file(const std::filesystem::path &file);
std::optional<bool>
holds(const std::filesystem::path &encrypted,
      const std::filesystem::path &plain); // [TargetEncryption.md#holds]
std::filesystem::path scratch_file();      // [TargetEncryption.md#scratch_file]
std::wstring message(age::Result result);
} // namespace target_encryption

} // namespace AFS_Core

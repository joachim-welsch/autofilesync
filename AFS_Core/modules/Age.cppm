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
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
export module afs_core.age;

export namespace AFS_Core {

namespace age { // [Age.md#age]
enum class Result {
  OK,
  Stopped,
  ReadFailed,
  WriteFailed,
  NotEncrypted,
  WrongKey,
  Damaged,
  CryptoFailed
}; // [Age.md#Result]
using Progress = std::function<bool(uint64_t)>; // [Age.md#Progress]
inline constexpr std::size_t CHUNK_BYTES = 64 * 1024;
std::optional<std::string> generate_identity(); // [Age.md#identity]
std::optional<std::string>
recipient_of(const std::string &identity); // [Age.md#identity]
bool valid_recipient(const std::string &recipient);
uint64_t encrypted_size(uint64_t plain_bytes);  // [Age.md#encrypted_size]
[[nodiscard]] bool encrypted(std::istream &in); // [Age.md#encrypted]
Result encrypt(std::istream &in, std::ostream &out,
               const std::string &recipient,
               const Progress &progress = {}); // [Age.md#encrypt]
Result decrypt(std::istream &in, std::ostream &out, const std::string &identity,
               const Progress &progress = {}); // [Age.md#decrypt]
} // namespace age

} // namespace AFS_Core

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
#include <string_view>
#include "AfsCommon.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <vector>
#include <filesystem>
#include <optional>
#include <string>
module afs_core.encryption_key;
import afs_core.age;
import afs_core.config;
import utilities.filesystem_util;
import utilities.logging;
import utilities.str_util;
import utilities.translation;

namespace AFS_Core {

namespace encryption_key {

namespace fs = std::filesystem;
using std::string;

namespace {
constexpr std::string_view IDENTITY_PREFIX = "AGE-SECRET-KEY-1";

string file_text(const std::vector<string> &identities,
                 const string &recipient) // [EncryptionKey.md#identity_file]
{
  string text = "# AutoFileSync - key of the encrypted targets. Keep a copy in "
                "a safe place.\n# public key: " +
                recipient + "\n";
  for (const string &identity : identities)
    text += identity + "\n";
  return text;
}

string trimmed(const string &line) // [EncryptionKey.md#adopt]
{
  const std::size_t first = line.find_first_not_of(" \t\r\n");
  const std::size_t last = line.find_last_not_of(" \t\r\n");
  return first == string::npos ? string()
                               : line.substr(first, last - first + 1);
}

string upper(string text)
{
  std::ranges::transform(text, text.begin(), [](unsigned char c) {
    return static_cast<char>(std::toupper(c));
  });
  return text;
}

bool store(const string &identity,
           const string &recipient) // [EncryptionKey.md#identities]
{
  std::vector<string> all{identity};
  for (const string &earlier : identities())
    if (earlier != identity)
      all.push_back(earlier);
  std::error_code ec;
  fs::create_directories(identity_file().parent_path(), ec);
  if (!fsu::write_private_file(identity_file(), file_text(all, recipient))) {
    log_error(translation::translate("encryption_key_not_writable"),
              identity_file().wstring());
    return false;
  }
  Config::instance().settings().encryption_recipient(recipient);
  Config::instance().set_changed();
  return true;
}
} // namespace

fs::path identity_file() // [EncryptionKey.md#identity_file]
{
#ifdef _TEST
  return fs::temp_directory_path() / "autofilesync-test-age-identity.txt";
#else
  return fs::path(Config::get_root_pathname()).parent_path() /
         "age-identity.txt";
#endif
}

std::vector<string> identities() // [EncryptionKey.md#identities]
{
  std::vector<string> found;
  std::ifstream file(identity_file());
  for (string line; std::getline(file, line);)
    if (line.starts_with(IDENTITY_PREFIX) && age::recipient_of(trimmed(line)))
      found.push_back(trimmed(line));
  return found;
}

std::optional<string> identity() // [EncryptionKey.md#identity]
{
  const std::vector<string> all = identities();
  return all.empty() ? std::nullopt : std::optional(all.front());
}

std::optional<string> recipient() // [EncryptionKey.md#recipient]
{
  const string configured =
      Config::instance().settings().encryption_recipient();
  return age::valid_recipient(configured) ? std::optional(configured)
                                          : std::nullopt;
}

bool create() // [EncryptionKey.md#create]
{
  if (identity() || recipient())
    return false;
  const std::optional<string> made = age::generate_identity();
  const std::optional<string> to =
      made ? age::recipient_of(*made) : std::nullopt;
  return to && store(*made, *to);
}

bool adopt(const string &given) // [EncryptionKey.md#adopt]
{
  const string text = trimmed(given);
  const std::optional<string> to = age::recipient_of(text);
  return to && store(upper(text), *to);
}

} // namespace encryption_key

} // namespace AFS_Core

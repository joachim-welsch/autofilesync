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
#include "AfsCommon.h"
#include <atomic>
#include <fstream>
#include <ostream>
#include <streambuf>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif
#include <filesystem>
#include <optional>
#include <string>
module afs_core.target_encryption;
import afs_core.encryption_key;
import utilities.translation;

namespace AFS_Core {

namespace target_encryption {

namespace fs = std::filesystem;
using translation::translate;

namespace {
class ComparingBuffer : public std::streambuf { // [TargetEncryption.md#holds]
  std::ifstream &expected_;
  bool same_ = true;
  std::vector<char> block_;

protected:
  std::streamsize xsputn(const char *data, std::streamsize size) override
  {
    block_.resize(static_cast<std::size_t>(size));
    expected_.read(block_.data(), size);
    same_ = same_ && expected_.gcount() == size &&
            std::equal(data, data + size, block_.begin());
    return size;
  }
  int_type overflow(int_type c) override
  {
    const char one = traits_type::to_char_type(c);
    return traits_type::eq_int_type(c, traits_type::eof()) ||
                   xsputn(&one, 1) == 1
               ? traits_type::not_eof(c)
               : traits_type::eof();
  }

public:
  explicit ComparingBuffer(std::ifstream &expected) : expected_(expected) {}
  bool same_to_the_end()
  {
    return same_ && expected_.peek() == traits_type::eof();
  }
};

int process_id()
{
#ifdef _WIN32
  return _getpid();
#else
  return getpid();
#endif
}
} // namespace

std::optional<std::wstring>
refusal(const SyncItem &item) // [TargetEncryption.md#refusal]
{
  if (!item.encrypt_target())
    return std::nullopt;
  if (item.two_way_sync())
    return translate("encryption_not_with_two_way");
  if (item.track_moves())
    return translate("encryption_not_with_track_moves");
  if (item.ssh_source())
    return translate("encryption_needs_local_source");
  return encryption_key::recipient()
             ? std::nullopt
             : std::optional(translate("encryption_key_missing"));
}

age::Result encrypt_file(
    const fs::path &plain, const fs::path &encrypted,
    const age::Progress &progress) // [TargetEncryption.md#encrypt_file]
{
  const std::optional<std::string> recipient = encryption_key::recipient();
  std::ifstream in(plain, std::ios::binary);
  if (!recipient)
    return age::Result::CryptoFailed;
  if (!in)
    return age::Result::ReadFailed;
  std::ofstream out(encrypted, std::ios::binary | std::ios::trunc);
  if (!out)
    return age::Result::WriteFailed;
  const age::Result result = age::encrypt(in, out, *recipient, progress);
  out.close();
  return result == age::Result::OK && !out ? age::Result::WriteFailed : result;
}

namespace {
age::Result decrypt_with(const std::string &identity, const fs::path &encrypted,
                         const fs::path &plain, const age::Progress &progress)
{
  std::ifstream in(encrypted, std::ios::binary);
  if (!in)
    return age::Result::ReadFailed;
  std::ofstream out(plain, std::ios::binary | std::ios::trunc);
  if (!out)
    return age::Result::WriteFailed;
  age::Result result = age::decrypt(in, out, identity, progress);
  out.close();
  if (result == age::Result::OK && !out)
    result = age::Result::WriteFailed;
  std::error_code ec;
  if (result != age::Result::OK) // [TargetEncryption.md#decrypt_file]
    fs::remove(plain, ec);
  return result;
}

std::optional<bool> held_under(const std::string &identity,
                               const fs::path &encrypted, const fs::path &plain)
{
  std::ifstream in(encrypted, std::ios::binary);
  std::ifstream expected(plain, std::ios::binary);
  if (!in || !expected)
    return std::nullopt;
  ComparingBuffer buffer(expected);
  std::ostream out(&buffer);
  const age::Result result = age::decrypt(in, out, identity);
  if (result == age::Result::WrongKey)
    return std::nullopt;
  return result == age::Result::OK && buffer.same_to_the_end();
}
} // namespace

age::Result decrypt_file(
    const fs::path &encrypted, const fs::path &plain,
    const age::Progress &progress) // [TargetEncryption.md#decrypt_file]
{
  age::Result result = age::Result::WrongKey;
  for (const std::string &identity :
       encryption_key::identities()) // [EncryptionKey.md#identities]
    if (result == age::Result::WrongKey)
      result = decrypt_with(identity, encrypted, plain, progress);
  return result;
}

bool encrypted_file(const fs::path &file)
{
  std::ifstream in(file, std::ios::binary);
  return in && age::encrypted(in);
}

std::optional<bool> holds(const fs::path &encrypted,
                          const fs::path &plain) // [TargetEncryption.md#holds]
{
  for (const std::string &identity : encryption_key::identities())
    if (const std::optional<bool> held = held_under(identity, encrypted, plain))
      return held;
  return std::nullopt;
}

fs::path scratch_file() // [TargetEncryption.md#scratch_file]
{
  static std::atomic<unsigned> counter{0};
  return fs::temp_directory_path() /
         ("autofilesync-encrypting-" + std::to_string(process_id()) + "-" +
          std::to_string(++counter) + ".tmp");
}

std::wstring message(age::Result result)
{
  switch (result) {
  case age::Result::NotEncrypted:
    return translate("encryption_not_encrypted");
  case age::Result::WrongKey:
    return translate("encryption_wrong_key");
  case age::Result::Damaged:
    return translate("encryption_damaged");
  case age::Result::ReadFailed:
    return translate("encryption_read_failed");
  case age::Result::WriteFailed:
    return translate("encryption_write_failed");
  case age::Result::Stopped:
    return translate("copy_cancelled");
  case age::Result::CryptoFailed:
    return translate("encryption_failed");
  case age::Result::OK:
    break;
  }
  return {};
}

} // namespace target_encryption

} // namespace AFS_Core

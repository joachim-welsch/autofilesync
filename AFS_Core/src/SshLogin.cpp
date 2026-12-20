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
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#ifdef _UNIX
#include <libssh/libssh.h>
#else
#ifdef _WIN32
#include <libssh2.h>
#endif
#endif
module afs_core.ssh_login;
import utilities.str_util;

namespace AFS_Core {

namespace ssh_login {

namespace {
std::string content_of(const std::string &key_file) // [SshLogin.md#content_of]
{
  std::ifstream in(std::filesystem::path(util::string_to_wstring(key_file)),
                   std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in),
                     std::istreambuf_iterator<char>());
}

std::optional<std::string>
format_refusal(const std::string &content) // [SshLogin.md#key_file_refusal]
{
  if (content.empty())
    return "ssh_key_file_missing";
  if (content.starts_with("PuTTY-User-Key-File"))
    return "ssh_key_file_putty";
  if (content.starts_with("ssh-") || content.starts_with("ecdsa-") ||
      content.starts_with("sk-"))
    return "ssh_key_file_public";
  const bool private_key =
      content.starts_with("-----BEGIN ") &&
      content.find("PRIVATE KEY-----") != std::string::npos;
  return private_key ? std::nullopt
                     : std::optional<std::string>("ssh_key_file_unknown");
}

#ifdef _UNIX
using PrivateKey = std::unique_ptr<ssh_key_struct, void (*)(ssh_key)>;

PrivateKey private_key_of(const SshAccount &account) // [SshLogin.md#passphrase]
{
  ssh_key key = nullptr;
  const bool opened =
      ssh_pki_import_privkey_file(account.key_file().c_str(),
                                  account.password().c_str(), nullptr, nullptr,
                                  &key) == SSH_OK;
  return PrivateKey(opened ? key : nullptr, ssh_key_free);
}
#endif
} // namespace

std::optional<std::string>
key_file_refusal(const SshAccount &account) // [SshLogin.md#key_file_refusal]
{
  if (account.key_file().empty())
    return std::nullopt;
  if (const auto refused = format_refusal(content_of(account.key_file())))
    return refused;
#ifdef _UNIX
  if (!private_key_of(account))
    return "ssh_key_passphrase_wrong";
#endif
  return std::nullopt;
}

#ifdef _UNIX
bool accepted(ssh_session session,
              const SshAccount &account) // [SshLogin.md#accepted]
{
  if (account.key_file().empty())
    return ssh_userauth_password(session, nullptr,
                                 account.password().c_str()) ==
           SSH_AUTH_SUCCESS;
  const PrivateKey key = private_key_of(account);
  return key && ssh_userauth_publickey(session, nullptr, key.get()) ==
                    SSH_AUTH_SUCCESS;
}
#else
#ifdef _WIN32
bool accepted(LIBSSH2_SESSION *session,
              const SshAccount &account) // [SshLogin.md#accepted-windows]
{
  const std::string &user = account.user();
  if (account.key_file().empty())
    return libssh2_userauth_password(session, user.c_str(),
                                     account.password().c_str()) == 0;
  const std::string key = content_of(account.key_file());
  return !key.empty() &&
         libssh2_userauth_publickey_frommemory(
             session, user.c_str(), user.size(), nullptr, 0, key.data(),
             key.size(), account.password().c_str()) == 0;
}
#endif
#endif

} // namespace ssh_login

} // namespace AFS_Core

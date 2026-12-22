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
#pragma once

#include <libssh/libssh.h>

namespace SSHTest {

inline int new_key(ssh_keytypes_e type, ssh_key *key) // [SshTestKey.md#new_key]
{
#if LIBSSH_VERSION_INT >= SSH_VERSION_INT(0, 12, 0)
  return ssh_pki_generate_key(type, nullptr, key);
#else
  const int bits = type == SSH_KEYTYPE_RSA          ? 2048
                   : type == SSH_KEYTYPE_ECDSA_P256 ? 256
                   : type == SSH_KEYTYPE_ECDSA_P384 ? 384
                   : type == SSH_KEYTYPE_ECDSA_P521 ? 521
                                                    : 0;
  return ssh_pki_generate(type, bits, key);
#endif
}

} // namespace SSHTest

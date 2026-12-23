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

#include <optional>
#include <string>

#ifdef _UNIX
#include <libssh/libssh.h>
#else
#ifdef _WIN32
#include <libssh2.h>
#endif
#endif
export module afs_core.ssh_login;
export import afs_core.ssh_account;

export namespace AFS_Core {

namespace ssh_login { // [SshLogin.md#ssh_login]

std::optional<std::string>
key_file_refusal(const SshAccount &account); // [SshLogin.md#key_file_refusal]
#ifdef _UNIX
[[nodiscard]] bool
accepted(ssh_session session,
         const SshAccount &account); // [SshLogin.md#accepted]
#else
#ifdef _WIN32
[[nodiscard]] bool
accepted(LIBSSH2_SESSION *session,
         const SshAccount &account); // [SshLogin.md#accepted-windows]
#endif
#endif

} // namespace ssh_login

} // namespace AFS_Core

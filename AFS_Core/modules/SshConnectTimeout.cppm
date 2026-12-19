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

#include <chrono>

#ifdef _UNIX
    #include <libssh/libssh.h>
#else
    #ifdef _WIN32
        #include <libssh2.h>
    #endif
#endif
export module afs_core.ssh_connect_timeout;

export namespace AFS_Core {

std::chrono::seconds ssh_connect_timeout();  // [SshConnectTimeout.md#apply_ssh_connect_timeout]
#ifdef _UNIX
void apply_ssh_connect_timeout(ssh_session session);  // [SshConnectTimeout.md#apply_ssh_connect_timeout]
#else
    #ifdef _WIN32
void apply_ssh_connect_timeout(LIBSSH2_SESSION* session);  // [SshConnectTimeout.md#windows-timeout-scope]
    #endif
#endif

} // namespace AFS_Core

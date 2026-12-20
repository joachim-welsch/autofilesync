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
#include <functional>
#include <optional>
#include <string>
export module afs_core.peer_server;
export import afs_core.peer_channel;

export namespace AFS_Core {

namespace peer_server { // [PeerServer.md#peer_server]

std::string greeting(); // [PeerServer.md#greeting]
void serve(PeerChannel &channel,
           const std::function<bool()> &wanted); // [PeerServer.md#serve]
std::optional<std::filesystem::path>
local_path(const std::string &remote); // [PeerServer.md#paths]
std::string remote_path(const std::filesystem::path &local);

} // namespace peer_server

} // namespace AFS_Core

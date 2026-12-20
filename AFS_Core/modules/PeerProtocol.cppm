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
#include <boost/property_tree/ptree_fwd.hpp>
#include <optional>
#include <string>
#include <UtilitiesConfig.h>
#include <cstdint>
#include <mutex>
#include <chrono>
#include <map>
#include <memory>
#include <utility>
#include <vector>
#include <fstream>
#include <system_error>
#include <filesystem>
#include <string_view>
export module afs_core.peer_protocol;
export import utilities.filesystem_util;

export namespace AFS_Core {

namespace peer_protocol { // [PeerProtocol.md#peer_protocol]

inline constexpr const char *VERSION = "1";
std::string
json_string(const std::string &text); // [PeerProtocol.md#json-output]
std::optional<boost::property_tree::ptree> parse(const std::string &line);
std::string reason_name(Utilities::FilesystemUtil::FileInfoResult
                            reason); // [PeerProtocol.md#reasons]
Utilities::FilesystemUtil::FileInfoResult reason_named(const std::string &name);
std::string refusal_line(Utilities::FilesystemUtil::FileInfoResult reason,
                         const std::string &message);

} // namespace peer_protocol

} // namespace AFS_Core

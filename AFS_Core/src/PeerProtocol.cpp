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
#include <algorithm>
#include <array>
#include <cstdio>
#include <sstream>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <optional>
#include <string>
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
module afs_core.peer_protocol;

namespace AFS_Core {

namespace peer_protocol {

namespace {
using Reason = fsu::FileInfoResult;
struct NamedReason {
  const char *name;
  Reason reason;
};
constexpr std::array NAMED_REASONS{
    NamedReason{"not_found", Reason::FileNotExist},
    NamedReason{"dir_not_found", Reason::DirectoryNotExist},
    NamedReason{"denied", Reason::PermissionDenied},
    NamedReason{"locked", Reason::FileLocked},
    NamedReason{"no_space", Reason::RemoteStorageFull},
    NamedReason{"read_only", Reason::ReadOnlyFilesystem},
    NamedReason{"bad_name", Reason::InvalidFileName},
    NamedReason{"path_too_long", Reason::PathTooLong},
    NamedReason{"too_large", Reason::FileTooLarge},
    NamedReason{"device", Reason::DeviceError},
    NamedReason{"cannot_create_dir", Reason::CannotCreateDirectory},
    NamedReason{"time", Reason::CannotSetFileAttributes},
    NamedReason{"read", Reason::ErrorReadFileInfo},
    NamedReason{"write",
                Reason::ErrorWriteFileInfo}}; // [PeerProtocol.md#reasons]
constexpr const char *UNNAMED = "failed";
} // namespace

std::string
json_string(const std::string &text) // [PeerProtocol.md#json-output]
{
  std::string out = "\"";
  for (const unsigned char c : text) {
    switch (c) {
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\r':
      out += "\\r";
      break;
    case '\t':
      out += "\\t";
      break;
    default:
      if (c < 0x20) {
        char escaped[8];
        std::snprintf(escaped, sizeof escaped, "\\u%04x", c);
        out += escaped;
      } else
        out += static_cast<char>(c);
    }
  }
  return out + "\"";
}

std::optional<boost::property_tree::ptree> parse(const std::string &line)
{
  boost::property_tree::ptree tree;
  try {
    std::istringstream in(line);
    boost::property_tree::read_json(in, tree);
  } catch (const std::exception &) {
    return std::nullopt;
  }
  return tree;
}

std::string reason_name(Reason reason) // [PeerProtocol.md#reasons]
{
  const Reason sent =
      reason == Reason::DiskFull ? Reason::RemoteStorageFull : reason;
  const auto found =
      std::ranges::find(NAMED_REASONS, sent, &NamedReason::reason);
  return found == NAMED_REASONS.end() ? UNNAMED : found->name;
}

Reason reason_named(const std::string &name)
{
  const auto found =
      std::ranges::find_if(NAMED_REASONS, [&](const NamedReason &named) {
        return name == named.name;
      });
  return found == NAMED_REASONS.end() ? Reason::UnknownError : found->reason;
}

std::string refusal_line(Reason reason, const std::string &message)
{
  return "{\"ok\":false,\"reason\":" + json_string(reason_name(reason)) +
         ",\"message\":" + json_string(message) + "}\n";
}

} // namespace peer_protocol

} // namespace AFS_Core

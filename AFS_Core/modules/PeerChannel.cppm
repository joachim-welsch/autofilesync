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
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include <openssl/types.h>
export module afs_core.peer_channel;
export import afs_core.device_identity;

export namespace AFS_Core {

enum class PeerFrame { Data, End, Aborted, Broken }; // [PeerChannel.md#frames]

void ignore_broken_pipes(); // [PeerChannel.md#broken-pipes]

class PeerChannel { // [PeerChannel.md#PeerChannel]
public:
  static constexpr size_t FRAME_LIMIT = 256 * 1024; // [PeerChannel.md#frames]
  PeerChannel(ssl_st *ssl, std::intptr_t socket);   // takes both over
  ~PeerChannel();
  PeerChannel(const PeerChannel &) = delete;
  PeerChannel &operator=(const PeerChannel &) = delete;
  static std::unique_ptr<PeerChannel>
  connect(const DeviceIdentity &identity, const std::string &host,
          uint16_t port); // [PeerChannel.md#connect]
  const std::string &peer_fingerprint() const { return peer_fingerprint_; }
  [[nodiscard]] bool read_line(std::string &line);
  [[nodiscard]] bool write(std::string_view bytes);
  [[nodiscard]] bool write_frame(std::string_view bytes);
  [[nodiscard]] bool end_frames(bool aborted = false);
  PeerFrame read_frame(std::string &bytes);
  bool
  wait_readable(std::chrono::seconds limit); // [PeerChannel.md#wait_readable]
  void set_timeout(int seconds);
  void interrupt(); // [PeerChannel.md#interrupt]
private:
  [[nodiscard]] bool fill();
  [[nodiscard]] bool read_exact(char *data, size_t size);
  ssl_st *ssl_;
  std::intptr_t socket_;
  std::string inbound_;
  std::string peer_fingerprint_;
};

} // namespace AFS_Core

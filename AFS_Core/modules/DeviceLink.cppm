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
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>
#include <ctime>

#include <openssl/types.h>
export module afs_core.device_link;
export import afs_core.device_identity;
export import afs_core.device_pairing;
export import afs_core.device;
export import afs_core.peer_channel;

export namespace AFS_Core {

struct PairRequest { // [DeviceLink.md#protocol]
  std::string token;
  Device device;
  uint16_t sftp_port = 0;
  std::string app_version;
};

struct HelloRequest {
  std::string device_id;
  uint16_t sftp_port = 0;
  std::string sftp_user;
  std::string sftp_password;
  bool serving =
      false; // the phone has its SFTP server open and asks for a pass [DeviceLink.md#serve]
  std::string app_version;
};

struct DeviceItem { // [DeviceLink.md#items]
  std::wstring name;
  std::string direction; // toPc, toPhone or both
  bool enabled = true;
};

struct ComputerPairRequest { // [DeviceLink.md#pair-computer]
  std::string proof;
  std::string name;
  uint16_t port = 0;
};

struct DiscoveryAnswer { // [DeviceLink.md#relayed-answers]
  std::string address;
  std::string text;
  bool operator==(const DiscoveryAnswer &) const = default;
};

class DeviceLink { // [DeviceLink.md#DeviceLink]
public:
  static constexpr uint16_t DEFAULT_PORT = 52381; // [DeviceLink.md#port]
  static DeviceLink &instance();
  ~DeviceLink();
  DeviceLink(const DeviceLink &) = delete;
  DeviceLink &operator=(const DeviceLink &) = delete;
  static std::filesystem::path default_dir(); // [DeviceLink.md#shared-files]
  [[nodiscard]] bool
  start(const std::filesystem::path &dir, uint16_t port = DEFAULT_PORT,
        uint16_t discovery_port = DEFAULT_PORT); // [DeviceLink.md#start]
  bool hosted_elsewhere()
      const; // [DeviceLink.md#shared-files] another process of this user listens
  uint16_t discovery_port() const { return discovery_port_; }
  uint16_t reply_port() const; // [DeviceLink.md#reply-port]
  std::vector<DiscoveryAnswer>
  discovery_answers(std::chrono::system_clock::time_point since)
      const; // [DeviceLink.md#relayed-answers]
  void stop();
  bool running() const { return running_; }
  uint16_t port() const { return port_; }
  uint16_t reachable_port()
      const; // [DeviceLink.md#shared-files] also when another process hosts the link
  std::string fingerprint() const;
  DevicePairing &pairing() { return pairing_; }
  PairingOffer
  offer(); // [DeviceLink.md#offer] works also when another process hosts the link
  std::optional<Device> take_paired(); // [DeviceLink.md#take_paired]
  std::optional<DevicePresence> presence(const std::string &device_id) const;
  bool serving(const std::string &device_id) const; // [Device.md#serving]
  void
  item_passed(const std::string &device_id,
              const std::wstring &item_name); // [Synchronize.md#device-items]
  static std::vector<DeviceItem>
  items_of(const std::string &device_id); // [DeviceLink.md#items]
  static void use_private_scope();        // [DeviceLink.md#use_private_scope]
private:
  using Send = std::function<bool(const std::string &line)>;
  DeviceLink() = default;
  [[nodiscard]] bool take_role();
  void release_role();
  [[nodiscard]] bool listen_on(uint16_t port);
  [[nodiscard]] bool prepare_tls();
  void accept_loop();
  void answer_discovery(); // [DeviceLink.md#discovery]
  bool open_discovery(uint16_t port);
  void write_presence_file() const;
  void session(std::intptr_t client, const std::string &peer_address);
  void handle(const std::string &line, const std::string &peer_fingerprint,
              const std::string &peer_address, const Send &send);
  std::string pair(const PairRequest &request, const std::string &peer_address);
  void hello(const HelloRequest &request, const std::string &peer_fingerprint,
             const std::string &peer_address, const Send &send);
  void serve(const Device &device, const HelloRequest &request,
             const Send &send); // [DeviceLink.md#serve]
  std::string pair_computer(
      const ComputerPairRequest &request, const std::string &peer_fingerprint,
      const std::string &peer_address); // [DeviceLink.md#pair-computer]
  void register_paired(const Device &device, const DevicePresence &presence);
  std::string discovery_reply(
      const std::string &request);         // [DeviceLink.md#pairing-discovery]
  bool awaited(const std::string &answer); // [DeviceLink.md#relayed-answers]
  void note_answer(const std::string &text, const std::string &address);
  enum class FileSessionAnswer { NotAsked, Refused, Taken };
  FileSessionAnswer
  file_session(ssl_st *ssl, std::intptr_t client, const std::string &line,
               const std::string &peer_fingerprint,
               const std::string &peer_address); // [DeviceLink.md#files]
  void end_file_sessions(bool all);
  [[nodiscard]] bool wait_for_pass(const std::string &device_id,
                                   const std::vector<DeviceItem> &items,
                                   const Send &send);

  std::optional<DeviceIdentity> identity_;
  ssl_ctx_st *ctx_ = nullptr;
  std::intptr_t listener_ = -1;
  std::intptr_t discovery_ = -1;
  uint16_t discovery_port_ = 0;
  struct TimedAnswer { // [DeviceLink.md#relayed-answers]
    std::chrono::system_clock::time_point received;
    DiscoveryAnswer answer;
  };
  std::vector<TimedAnswer> answers_;
  std::filesystem::path dir_;
  std::intptr_t role_handle_ = -1;
  uint16_t port_ = 0;
  std::atomic_bool running_{false};
  std::stop_source stop_; // [DeviceLink.md#stop_]
  std::jthread thread_;
  DevicePairing pairing_;
  mutable std::mutex mutex_;
  std::condition_variable_any passed_; // [DeviceLink.md#serve]
  std::set<std::wstring> pending_items_;
  std::map<std::string, DevicePresence> presence_;
  struct FileSession { // [DeviceLink.md#files]
    std::shared_ptr<PeerChannel> channel;
    std::shared_ptr<std::atomic_bool> done;
    std::jthread thread;
  };
  std::list<FileSession> file_sessions_;
};

} // namespace AFS_Core

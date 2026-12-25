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
#include <chrono>
#include <format>
#include "AfsCommon.h"
#include <mutex>
#include <string>
#include <iostream>
#include <stdexcept>
#include <sstream>
#include <ctime>

#ifdef _UNIX
#include <libssh/sftp.h>
#else
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h> // MinGW: link with -lws2_32 -lssh2 in Makefile/CMakeLists.txt
#endif
#endif
#ifdef _UNIX
#else
#ifdef _WIN32
#include <libssh2.h>
#include <libssh2_sftp.h>
#endif
#endif
module afs_core.ssh_file_inspector;
import afs_core.host_connect;
import afs_core.sync_file_ssh;
import afs_core.ssh_host_key_verification;
import afs_core.ssh_login;
import afs_core.libssh2_init;
import afs_core.cloud_store;
import afs_core.ssh_connect_timeout;
import utilities.translation;
import utilities.calendar_time;

namespace AFS_Core {

std::string time_to_iso(time_t t) // [SshFileInspector.md#time_to_iso]
{
  return std::format(
      "{:%F %T}",
      calendar_time::local(std::chrono::system_clock::from_time_t(t)));
}

static RemoteFileInfo
inspect_webdav(const SshAccount &account,
               const std::string &remote_path) // [SshFileInspector.md#webdav]
{
  RemoteFileInfo info{};
  info.last_modified_iso = "N/A";
  const auto entry = cloud_store::stat(account, remote_path);
  if (!entry)
    return info;
  info.exists = true;
  info.size_bytes = entry->size;
  info.raw_mtime = entry->mtime;
  info.last_modified_iso = time_to_iso(info.raw_mtime);
  return info;
}

#ifdef _UNIX
SshFileInspector::SshFileInspector(const SshAccount &account)
    : account_(account)
{
  if (!cloud_store::handles(account)) // [SshFileInspector.md#webdav]
    connection_.connect(account);
}

SshFileInspector::~SshFileInspector() = default;

RemoteFileInfo SshFileInspector::inspect_file(const std::string &remote_path)
{
  if (cloud_store::handles(account_)) // [SshFileInspector.md#webdav]
    return inspect_webdav(account_, remote_path);
  RemoteFileInfo info{};
  info.last_modified_iso = "N/A";
  const std::string sftp_path =
      win_to_sftp_path(remote_path); // [SshFileInspector.md#path-separators]
  const auto attributes = connection_.stat(sftp_path);
  if (!attributes) {
    const int err = sftp_get_error(
        connection_.sftp()); // [SshFileInspector.md#absence-vs-failure]
    if (err == SSH_FX_NO_SUCH_FILE || err == SSH_FX_NO_SUCH_PATH)
      return info;
    const bool lost =
        err == SSH_FX_NO_CONNECTION || err == SSH_FX_CONNECTION_LOST ||
        !ssh_is_connected(connection_.ssh()); // [SshFileInspector.md#lost-line]
    if (lost)
      throw RemoteFailure(
          Utilities::FilesystemUtil::FileInfoResult::ConnectionLost,
          translation::translate_utf8("connection_lost"));
    throw std::runtime_error(translation::translate_utf8("sftp_stat_failed") +
                             std::to_string(err) + "): " + sftp_path);
  }
  info.exists = true;
  info.size_bytes = attributes->size;
  info.raw_mtime = attributes->mtime;
  info.last_modified_iso = time_to_iso(info.raw_mtime);
  return info;
}

#else
#ifdef _WIN32

static void init_winsock() // [SshFileInspector.md#init_winsock]
{
  static std::once_flag initialized;
  std::call_once(initialized, [] {
    WSADATA wsadata;
    if (WSAStartup(MAKEWORD(2, 2), &wsadata) != 0)
      throw std::runtime_error(
          translation::translate_utf8("wsastartup_failed"));
  });
}

SshFileInspector::SshFileInspector(
    const SshAccount &account) // [SshFileInspector.md#shared-message-ids]
    : account_(account)
{
  if (cloud_store::handles(account)) // [SshFileInspector.md#webdav]
    return;
  init_winsock();
  ensure_libssh2_initialized();

  const HostConnection attempt = connect_host(
      account.host(), account.port()); // [HostConnect.md#connect_host]
  sock_ = attempt.socket;
  if (attempt.failure == ConnectFailure::Resolve)
    throw SshUnreachable(
        translation::translate_utf8("host_name_not_resolvable") +
        account.host());
  if (attempt.failure == ConnectFailure::Connect)
    throw SshUnreachable(translation::translate_utf8("server_connect_failed"));

  my_ssh_session_ = libssh2_session_init();
  if (!my_ssh_session_) {
    closesocket(sock_);
    sock_ = INVALID_SOCKET;
    throw std::runtime_error(
        translation::translate_utf8("ssh_session_create_error"));
  }
  apply_ssh_connect_timeout(my_ssh_session_);

  int rc = libssh2_session_handshake(my_ssh_session_, sock_);
  if (rc) {
    cleanup();
    throw std::runtime_error(
        translation::translate_utf8("ssh_handshake_failed"));
  }

  if (!(account.host_key().empty()
            ? verify_ssh_host_key(my_ssh_session_, account.host(),
                                  account.port())
            : verify_pinned_host_key(my_ssh_session_, account.host_key(),
                                     account.host()))) {
    cleanup();
    throw RemoteFailure(
        Utilities::FilesystemUtil::FileInfoResult::ServerNotTrusted,
        translation::translate_utf8("host_key_verification_failed"));
  }

  rc = ssh_login::accepted(my_ssh_session_, account) ? 0 : -1;
  if (rc) {
    cleanup();
    throw std::runtime_error(translation::translate_utf8("ssh_auth_failed"));
  }

  sftp_session_ptr_ = libssh2_sftp_init(my_ssh_session_);
  if (!sftp_session_ptr_) {
    cleanup();
    throw std::runtime_error(translation::translate_utf8("sftp_init_failed"));
  }
}

SshFileInspector::~SshFileInspector() { cleanup(); }

static bool
line_lost(int rc,
          unsigned long sftp_error) // [SshFileInspector.md#lost-line]
{
  if (rc == LIBSSH2_ERROR_SFTP_PROTOCOL)
    return sftp_error == LIBSSH2_FX_NO_CONNECTION ||
           sftp_error == LIBSSH2_FX_CONNECTION_LOST;
  return rc == LIBSSH2_ERROR_SOCKET_SEND || rc == LIBSSH2_ERROR_SOCKET_RECV ||
         rc == LIBSSH2_ERROR_SOCKET_DISCONNECT ||
         rc == LIBSSH2_ERROR_CHANNEL_CLOSED;
}

void SshFileInspector::cleanup()
{
  if (sftp_session_ptr_) {
    libssh2_sftp_shutdown(sftp_session_ptr_);
    sftp_session_ptr_ = nullptr;
  }
  if (my_ssh_session_) {
    libssh2_session_disconnect(my_ssh_session_, "Normal shutdown");
    libssh2_session_free(my_ssh_session_);
    my_ssh_session_ = nullptr;
  }
  if (sock_ != INVALID_SOCKET) {
    closesocket(sock_);
    sock_ = INVALID_SOCKET;
  }
}

RemoteFileInfo SshFileInspector::inspect_file(const std::string &remote_path)
{
  if (cloud_store::handles(account_)) // [SshFileInspector.md#webdav]
    return inspect_webdav(account_, remote_path);
  RemoteFileInfo info{};
  info.exists = false;
  info.size_bytes = 0;
  info.raw_mtime = 0;
  info.last_modified_iso = "N/A";

  if (!sftp_session_ptr_) {
    return info;
  }
  auto sftp_path = remote_path;
#ifdef WIN32
  sftp_path = win_to_sftp_path(
      remote_path); // [SshFileInspector.md#no-double-path-translation]
#endif
  LIBSSH2_SFTP_ATTRIBUTES attrs;
  int rc = libssh2_sftp_stat(sftp_session_ptr_, sftp_path.c_str(), &attrs);

  if (rc != 0) {
    const unsigned long err = libssh2_sftp_last_error(
        sftp_session_ptr_); // [SshFileInspector.md#absence-vs-failure]
    if (rc == LIBSSH2_ERROR_SFTP_PROTOCOL &&
        (err == LIBSSH2_FX_NO_SUCH_FILE || err == LIBSSH2_FX_NO_SUCH_PATH)) {
      info.exists = false;
      return info;
    }
    if (line_lost(rc, err)) // [SshFileInspector.md#lost-line]
      throw RemoteFailure(
          Utilities::FilesystemUtil::FileInfoResult::ConnectionLost,
          translation::translate_utf8("connection_lost"));
    throw std::runtime_error(translation::translate_utf8("sftp_stat_failed") +
                             std::to_string(err) + "): " + remote_path);
  }
#ifdef WIN32
  if (remote_path.empty()) {
    info.exists = false;
    return info;
  }
#endif
  info.exists = true;
  info.size_bytes = attrs.filesize;
  info.raw_mtime = static_cast<time_t>(attrs.mtime);
  info.last_modified_iso = time_to_iso(info.raw_mtime);

  return info;
}

#else // fallback for unsupported platforms

SshFileInspector::SshFileInspector(const SshAccount &account)
    : account_(account)
{
  throw std::runtime_error(
      translation::translate_utf8("ssh_unsupported_platform"));
}

SshFileInspector::~SshFileInspector() {}

void SshFileInspector::cleanup() {}

RemoteFileInfo SshFileInspector::inspect_file(const std::string &remote_path)
{
  if (cloud_store::handles(account_)) // [SshFileInspector.md#webdav]
    return inspect_webdav(account_, remote_path);
  RemoteFileInfo info{};
  info.exists = false;
  info.size_bytes = 0;
  info.raw_mtime = 0;
  info.last_modified_iso = "N/A";
  return info;
}

#endif // _WIN32
#endif // _UNIX

} // namespace AFS_Core

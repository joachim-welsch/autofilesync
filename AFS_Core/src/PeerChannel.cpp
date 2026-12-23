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
#include <array>
#include <bit>
#include <csignal>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
module afs_core.peer_channel;
import afs_core.ssh_unreachable;
import utilities.str_util;
import utilities.translation;

namespace AFS_Core {

namespace {

constexpr int CONNECT_TIMEOUT_SECONDS = 5; // [PeerChannel.md#connect]
constexpr int IO_TIMEOUT_SECONDS = 30;
constexpr size_t LINE_LIMIT = 64 * 1024;
constexpr uint32_t ABORT_MARK = 0xffffffffu; // [PeerChannel.md#frames]
constexpr size_t LENGTH_BYTES = 4;

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket NO_SOCKET = INVALID_SOCKET;
void close_socket(Socket s) { closesocket(s); }
void set_blocking(Socket s, bool blocking)
{
  u_long mode = blocking ? 0 : 1;
  ioctlsocket(s, FIONBIO, &mode);
}
constexpr int BOTH_DIRECTIONS = SD_BOTH;
#else
using Socket = int;
constexpr Socket NO_SOCKET = -1;
void close_socket(Socket s) { ::close(s); }
void set_blocking(Socket s, bool blocking)
{
  const int flags = fcntl(s, F_GETFL, 0);
  fcntl(s, F_SETFL, blocking ? flags & ~O_NONBLOCK : flags | O_NONBLOCK);
}
constexpr int BOTH_DIRECTIONS = SHUT_RDWR;
#endif

bool ready(Socket s, bool for_writing, int seconds)
{
  fd_set set;
  FD_ZERO(&set);
  FD_SET(s, &set);
  timeval wait{seconds, 0};
  return select(static_cast<int>(s) + 1, for_writing ? nullptr : &set,
                for_writing ? &set : nullptr, nullptr, &wait) > 0;
}

bool connected_in_time(Socket s, const sockaddr *address,
                       socklen_t length) // [PeerChannel.md#connect]
{
  set_blocking(s, false);
  const bool immediately = ::connect(s, address, length) == 0;
  int error = 0;
  socklen_t size = sizeof error;
  const bool ok = immediately ||
                  (ready(s, true, CONNECT_TIMEOUT_SECONDS) &&
                   getsockopt(s, SOL_SOCKET, SO_ERROR,
                              reinterpret_cast<char *>(&error), &size) == 0 &&
                   error == 0);
  set_blocking(s, true);
  return ok;
}

Socket open_socket(const std::string &host, uint16_t port)
{
#ifdef _WIN32
  WSADATA data;
  WSAStartup(MAKEWORD(2, 2), &data);
#endif
  addrinfo hints{};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo *found = nullptr;
  if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) !=
          0 ||
      !found)
    throw SshUnreachable(
        translation::translate_utf8("host_name_not_resolvable") + host);
  const Socket s =
      socket(found->ai_family, found->ai_socktype, found->ai_protocol);
  const bool ok = s != NO_SOCKET &&
                  connected_in_time(s, found->ai_addr,
                                    static_cast<socklen_t>(found->ai_addrlen));
  freeaddrinfo(found);
  if (ok)
    return s;
  if (s != NO_SOCKET)
    close_socket(s);
  throw SshUnreachable(translation::translate_utf8("computer_not_reachable") +
                       host);
}

SSL *client_tls(const DeviceIdentity &identity,
                Socket s) // [PeerChannel.md#tls]
{
  SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());
  if (!ctx)
    return nullptr;
  SSL_CTX_set_min_proto_version(ctx, TLS1_3_VERSION);
  BIO *certificate_bio =
      BIO_new_mem_buf(identity.certificate_pem().data(),
                      static_cast<int>(identity.certificate_pem().size()));
  X509 *certificate =
      PEM_read_bio_X509(certificate_bio, nullptr, nullptr, nullptr);
  BIO_free(certificate_bio);
  BIO *key_bio = BIO_new_mem_buf(identity.key_pem().data(),
                                 static_cast<int>(identity.key_pem().size()));
  EVP_PKEY *key = PEM_read_bio_PrivateKey(key_bio, nullptr, nullptr, nullptr);
  BIO_free(key_bio);
  const bool ok = certificate && key &&
                  SSL_CTX_use_certificate(ctx, certificate) == 1 &&
                  SSL_CTX_use_PrivateKey(ctx, key) == 1;
  X509_free(certificate);
  EVP_PKEY_free(key);
  SSL_CTX_set_verify(
      ctx, SSL_VERIFY_NONE,
      nullptr); // the caller compares the fingerprint [PeerChannel.md#tls]
  SSL *ssl = ok ? SSL_new(ctx) : nullptr;
  SSL_CTX_free(ctx);
  if (ssl &&
      (SSL_set_fd(ssl, static_cast<int>(s)) != 1 || SSL_connect(ssl) != 1)) {
    SSL_free(ssl);
    ssl = nullptr;
  }
  return ssl;
}

void set_socket_timeouts(Socket s, int seconds)
{
#ifdef _WIN32
  DWORD timeout = static_cast<DWORD>(seconds) * 1000;
  const char *value = reinterpret_cast<const char *>(&timeout);
  const int size = sizeof timeout;
#else
  timeval timeout{seconds, 0};
  const void *value = &timeout;
  const socklen_t size = sizeof timeout;
#endif
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, value, size);
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, value, size);
}

constexpr uint32_t big_endian(uint32_t value) // [PeerChannel.md#frames]
{
  return std::endian::native == std::endian::big ? value : std::byteswap(value);
}

constexpr std::array<char, LENGTH_BYTES> length_bytes(uint32_t length)
{
  return std::bit_cast<std::array<char, LENGTH_BYTES>>(big_endian(length));
}
static_assert(length_bytes(0x01020304) ==
              std::array<char, LENGTH_BYTES>{1, 2, 3, 4});

} // namespace

void ignore_broken_pipes() // [PeerChannel.md#broken-pipes]
{
#ifndef _WIN32
  std::signal(SIGPIPE, SIG_IGN);
#endif
}

PeerChannel::PeerChannel(ssl_st *ssl, std::intptr_t socket)
    : ssl_(ssl), socket_(socket)
{
  X509 *peer = SSL_get1_peer_certificate(ssl_);
  peer_fingerprint_ = certificate_fingerprint(peer);
  X509_free(peer);
}

PeerChannel::~PeerChannel()
{
  SSL_shutdown(ssl_);
  SSL_free(ssl_);
  close_socket(static_cast<Socket>(socket_));
}

std::unique_ptr<PeerChannel>
PeerChannel::connect(const DeviceIdentity &identity, const std::string &host,
                     uint16_t port) // [PeerChannel.md#connect]
{
  ignore_broken_pipes();
  const Socket s = open_socket(host, port);
  const int on = 1;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&on),
             sizeof on); // [PeerChannel.md#no-delay]
  set_socket_timeouts(s, IO_TIMEOUT_SECONDS);
  SSL *ssl = client_tls(identity, s);
  if (!ssl) {
    close_socket(s);
    throw SshUnreachable(translation::translate_utf8("computer_not_reachable") +
                         host);
  }
  return std::make_unique<PeerChannel>(ssl, static_cast<std::intptr_t>(s));
}

bool PeerChannel::fill()
{
  char chunk[16 * 1024];
  const int n = SSL_read(ssl_, chunk, sizeof chunk);
  if (n <= 0)
    return false;
  inbound_.append(chunk, static_cast<size_t>(n));
  return true;
}

bool PeerChannel::read_line(std::string &line)
{
  size_t end = 0;
  while ((end = inbound_.find('\n')) == std::string::npos)
    if (inbound_.size() > LINE_LIMIT || !fill())
      return false;
  line = inbound_.substr(0, end);
  inbound_.erase(0, end + 1);
  return true;
}

bool PeerChannel::read_exact(char *data, size_t size)
{
  while (inbound_.size() < size)
    if (!fill())
      return false;
  inbound_.copy(data, size);
  inbound_.erase(0, size);
  return true;
}

bool PeerChannel::write(std::string_view bytes)
{
  for (size_t done = 0; done < bytes.size();) {
    const int n = SSL_write(ssl_, bytes.data() + done,
                            static_cast<int>(bytes.size() - done));
    if (n <= 0)
      return false;
    done += static_cast<size_t>(n);
  }
  return true;
}

bool PeerChannel::write_frame(std::string_view bytes) // [PeerChannel.md#frames]
{
  const auto length = length_bytes(static_cast<uint32_t>(bytes.size()));
  return write(std::string_view(length.data(), length.size())) && write(bytes);
}

bool PeerChannel::end_frames(bool aborted)
{
  const auto length = length_bytes(aborted ? ABORT_MARK : 0);
  return write(std::string_view(length.data(), length.size()));
}

PeerFrame PeerChannel::read_frame(std::string &bytes) // [PeerChannel.md#frames]
{
  std::array<char, LENGTH_BYTES> raw{};
  if (!read_exact(raw.data(), raw.size()))
    return PeerFrame::Broken;
  const uint32_t length = big_endian(std::bit_cast<uint32_t>(raw));
  if (length == 0)
    return PeerFrame::End;
  if (length == ABORT_MARK)
    return PeerFrame::Aborted;
  if (length > FRAME_LIMIT)
    return PeerFrame::Broken;
  bytes.resize(length);
  return read_exact(bytes.data(), length) ? PeerFrame::Data : PeerFrame::Broken;
}

bool PeerChannel::wait_readable(
    std::chrono::seconds limit) // [PeerChannel.md#wait_readable]
{
  return !inbound_.empty() || SSL_pending(ssl_) > 0 ||
         ready(static_cast<Socket>(socket_), false,
               static_cast<int>(limit.count()));
}

void PeerChannel::set_timeout(int seconds)
{
  set_socket_timeouts(static_cast<Socket>(socket_), seconds);
}

void PeerChannel::interrupt() // [PeerChannel.md#interrupt]
{
  shutdown(static_cast<Socket>(socket_), BOTH_DIRECTIONS);
}

} // namespace AFS_Core

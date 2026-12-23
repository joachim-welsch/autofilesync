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
#include <functional>
#include <algorithm>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <cstring>
#include <deque>
#include <limits>
#include <memory>
#include <vector>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef _UNIX
#include <libssh/libssh.h>
#include <libssh/sftp.h>
#else
#ifdef _WIN32
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#include <winsock2.h>
#include <ws2tcpip.h>
#include <libssh2.h>
#include <libssh2_sftp.h>
#pragma comment(lib, "ws2_32.lib")
#endif
#endif
#include <string>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <chrono>
#include <map>
#include <utility>
#include <system_error>
#include <string_view>
module afs_core.sync_file_ssh;
import afs_core.host_connect;
import afs_core.ssh_host_key_verification;
import afs_core.ssh_login;
import afs_core.libssh2_init;
import afs_core.sftp_connection;
import afs_core.ssh_unreachable;
import afs_core.cloud_store;
import afs_core.web_dav;
import afs_core.http_client;
import afs_core.s3;
import afs_core.google_auth;
import afs_core.copy_log;
import afs_core.transfer_limit;
import afs_core.config;
import afs_core.parallel_sync;
import afs_core.synchronize;
import utilities.segmented_transfer;
import afs_core.ssh_connect_timeout;
import utilities.translation;
import utilities.filesystem_util;
import utilities.str_util;
import utilities.file_time;
import utilities.file_name;
import utilities.logging;

namespace AFS_Core {

static void
report_transferred(uint64_t bytes) // [SyncFileSsh.md#transfer-limit]
{
  Synchronize::report_copied_bytes(bytes);
  transfer_limit::pace(bytes);
}

using std::wstring;
using util::string_to_wstring;
using util::wstring_to_string;

namespace {
bool listed(const std::string &name,
            const std::string &remote_path) // [SyncFileSsh.md#entry-names]
{
  if (name == "." || name == "..")
    return false;
  if (fsu::plain_entry_name(name))
    return true;
  log_error(translation::translate("remote_entry_name_rejected"),
            string_to_wstring(remote_path), string_to_wstring(name));
  return false;
}
} // namespace

#ifdef _TEST
std::atomic<int> ssh_is_directory_call_count{0};
std::atomic<int> ssh_segmented_files{0}; // [SyncFileSsh.md#segments]
std::atomic<int> ssh_helper_segments{0};
#endif

std::string win_to_sftp_path(const std::string &win)
{
  std::string p = win;
  std::replace(p.begin(), p.end(), '\\', '/');
  if (p.size() >= 2 && std::isalpha(p[0]) &&
      p[1] == ':') // "C:/..." becomes "/C:/..."
    p = "/" + p;
  return p;
}

namespace {
void keep_local_time(
    const wstring &local_path,
    std::time_t mtime) // [SyncFileSsh.md#transfer-keeps-the-modification-time]
{
  std::error_code ec;
  std::filesystem::last_write_time(local_path, file_time::to_file_time(mtime),
                                   ec);
  if (ec)
    log_error(translation::translate("file_time_not_settable"), local_path,
              string_to_wstring(ec.message()));
}

std::time_t local_time_of(const wstring &path)
{
  std::error_code ec;
  const auto time = std::filesystem::last_write_time(path, ec);
  return ec ? 0 : file_time::to_time_t(time);
}

thread_local fsu::FileInfoResult failure_reason =
    fsu::FileInfoResult::OK; // [SyncFileSsh.md#failure-reason]

thread_local bool target_kept = true; // [SyncFileSsh.md#target-kept]

void note_reason(fsu::FileInfoResult reason) // [SyncFileSsh.md#failure-reason]
{
  if (reason != fsu::FileInfoResult::OK)
    failure_reason = reason;
}

void report_unkept(const wstring &dest, bool time_kept,
                   bool rights_kept) // [SyncFileSsh.md#unkept-is-reported]
{
  if (!time_kept)
    report_sync_error(translation::translate("file_time_not_settable") + dest);
  if (!rights_kept)
    report_sync_error(
        fsu::make_error_message(fsu::FileInfoResult::CannotSetFileAttributes) +
        L": " + dest);
}
} // namespace

#ifdef _WIN32
namespace {
bool sftp_write_all(LIBSSH2_SFTP_HANDLE *file, const char *data,
                    size_t length) // [SyncFileSsh.md#short-write]
{
  while (length > 0) {
    ssize_t written = libssh2_sftp_write(file, data, length);
    if (written <= 0)
      return false;
    data += written;
    length -= static_cast<size_t>(written);
  }
  return true;
}

bool keep_remote_time(
    LIBSSH2_SFTP *sftp, const std::string &remote_path,
    std::time_t mtime) // [SyncFileSsh.md#transfer-keeps-the-modification-time]
{
  LIBSSH2_SFTP_ATTRIBUTES attributes{};
  attributes.flags = LIBSSH2_SFTP_ATTR_ACMODTIME;
  attributes.atime = static_cast<unsigned long>(mtime);
  attributes.mtime = static_cast<unsigned long>(mtime);
  if (libssh2_sftp_setstat(sftp, remote_path.c_str(), &attributes) == 0)
    return true;
  log_error(translation::translate("file_time_not_settable"),
            string_to_wstring(remote_path));
  return false;
}

constexpr unsigned long WRITE_FLAGS =
    LIBSSH2_FXF_WRITE | LIBSSH2_FXF_CREAT | LIBSSH2_FXF_TRUNC;
constexpr unsigned long PERMISSION_BITS = 0777;

bool permission_denied(
    LIBSSH2_SESSION *session,
    LIBSSH2_SFTP *sftp) // [SyncFileSsh.md#read-only-target-made-writable]
{
  return libssh2_session_last_errno(session) == LIBSSH2_ERROR_SFTP_PROTOCOL &&
         libssh2_sftp_last_error(sftp) == LIBSSH2_FX_PERMISSION_DENIED;
}

LIBSSH2_SFTP_HANDLE *
open_for_write(LIBSSH2_SESSION *session, LIBSSH2_SFTP *sftp,
               const std::string &remote_path,
               long mode) // [SyncFileSsh.md#read-only-target-made-writable]
{
  LIBSSH2_SFTP_HANDLE *file =
      libssh2_sftp_open(sftp, remote_path.c_str(), WRITE_FLAGS, mode);
  if (file || !permission_denied(session, sftp))
    return file;
  LIBSSH2_SFTP_ATTRIBUTES attributes{};
  if (libssh2_sftp_stat(sftp, remote_path.c_str(), &attributes) != 0)
    return nullptr;
  attributes.flags = LIBSSH2_SFTP_ATTR_PERMISSIONS;
  attributes.permissions =
      (attributes.permissions & PERMISSION_BITS) | LIBSSH2_SFTP_S_IWUSR;
  if (libssh2_sftp_setstat(sftp, remote_path.c_str(), &attributes) != 0)
    return nullptr;
  return libssh2_sftp_open(sftp, remote_path.c_str(), WRITE_FLAGS, mode);
}

class WinsockInit {
public:
  WinsockInit()
  {
    WSADATA wsadata;
    WSAStartup(MAKEWORD(2, 0), &wsadata);
  }
  ~WinsockInit() { WSACleanup(); }
};

static WinsockInit winsock_init;

bool verify_host_key(
    LIBSSH2_SESSION *session,
    const SshAccount
        &account) // [SshHostKeyVerification.md#verify_pinned_host_key]
{
  const bool trusted =
      account.host_key().empty()
          ? verify_ssh_host_key(session, account.host(), account.port())
          : verify_pinned_host_key(session, account.host_key(), account.host());
  if (!trusted)
    note_reason(fsu::FileInfoResult::
                    ServerNotTrusted); // [SyncFileSsh.md#failure-reason]
  return trusted;
}
} // namespace
#endif

std::optional<SshAccount> get_account_from_path(const wstring &path)
{
  auto colon_pos = path.find(L':');
  if (colon_pos == wstring::npos || colon_pos == 0) {
    return std::nullopt;
  }
  std::string ssh_name = wstring_to_string(path.substr(0, colon_pos));
  return Config::instance().find_ssh_account_by_name(ssh_name);
}

std::string get_remote_path(const wstring &path)
{
  auto colon_pos = path.find(L':');
  if (colon_pos == wstring::npos) {
    return wstring_to_string(path);
  }
  return wstring_to_string(path.substr(colon_pos + 1));
}

namespace {
using Progress = SegmentedTransfer::Progress;
using Stream = SegmentedTransfer::Stream;
using OwnStream = std::function<bool(const Segment &, const Progress &)>;

struct Segmenting { // [SyncFileSsh.md#segments]
  SegmentPolicy policy;
  SegmentedTransfer::Helpers helpers;
  bool wanted(uint64_t size) const
  {
    return helpers.pool != nullptr && policy.segmented(size);
  }
};

Segmenting segmenting_for(const wstring &remote_place)
{
  const auto account = get_account_from_path(remote_place);
  return {parallel_sync::segment_policy(Config::instance().settings()),
          account ? Synchronize::stream_helpers(account->name())
                  : SegmentedTransfer::Helpers{}};
}

Segmenting
segmenting_between(const wstring &src,
                   const wstring &dest) // [SyncFileSsh.md#relay-accounts]
{
  Segmenting segmenting = segmenting_for(src);
  const auto there = segmenting_for(dest).helpers.allowed;
  if (const auto here = segmenting.helpers.allowed; here && there)
    segmenting.helpers.allowed = [here, there] {
      return std::min(here(), there());
    };
  return segmenting;
}

SegmentedTransfer::Helpers in_stop_scope(
    SegmentedTransfer::Helpers helpers) // [SyncFileSsh.md#helper-stop]
{
  if (!helpers.open)
    return helpers;
  helpers.open = [open = std::move(helpers.open),
                  stop = Synchronize::current_stop()] {
    const Synchronize::StopScope scope(stop);
    Stream stream = open();
    if (!stream)
      return Stream();
    return Stream(
        [stream = std::move(stream), stop](const Segment &segment,
                                           const Progress &progress) mutable {
          const Synchronize::StopScope scope(stop);
          return stream(segment, progress);
        });
  };
  return helpers;
}

bool segments_done(uint64_t size, const Segmenting &segmenting,
                   const OwnStream &own) // [SyncFileSsh.md#segments]
{
  SegmentedTransfer transfer(size, segmenting.policy);
  const bool done = transfer.run(
      [&own, &transfer](const Segment &segment, const Progress &progress) {
        return own(segment, [&progress, &transfer](uint64_t added) {
          progress(added);
          Synchronize::report_copied_bytes(
              transfer.transferred()); // [SegmentedTransfer.md#transferred]
        });
      },
      in_stop_scope(segmenting.helpers),
      [stop = Synchronize::current_stop()] { // [SyncFileSsh.md#helper-stop]
        return stop.stop_requested() || sync_abandoned();
      });
#ifdef _TEST
  ++ssh_segmented_files;
  ssh_helper_segments += static_cast<int>(transfer.stats().helper_segments);
#endif
  log_debug(L"segments: most streams " +
            std::to_wstring(transfer.stats().most_streams));
  return done;
}

uint64_t local_size_of(const wstring &path)
{
  std::error_code ec;
  const auto size = std::filesystem::file_size(std::filesystem::path(path), ec);
  return ec ? 0 : static_cast<uint64_t>(size);
}

class PartFile { // [SyncFileSsh.md#segmented-download]
  std::filesystem::path part_;
  std::fstream file_;
  bool published_ = false;

public:
  PartFile(const wstring &dest, uint64_t size) : part_(dest + PART_SUFFIX)
  {
    std::error_code ec;
    std::ofstream(part_, std::ios::binary).close();
    std::filesystem::resize_file(part_, size, ec);
    if (!ec)
      file_.open(part_, std::ios::in | std::ios::out | std::ios::binary);
  }
  ~PartFile()
  {
    std::error_code ec;
    file_.close();
    if (!published_)
      std::filesystem::remove(part_, ec);
  }
  PartFile(const PartFile &) = delete;
  PartFile &operator=(const PartFile &) = delete;
  bool open() const { return file_.is_open(); }
  std::fstream &file() { return file_; }
  const std::filesystem::path &path() const { return part_; }
  bool publish(const wstring &dest)
  {
    std::error_code ec;
    file_.close();
    if (!file_.fail())
      std::filesystem::rename(part_, std::filesystem::path(dest), ec);
    published_ = !ec && !file_.fail();
    return published_;
  }
};

struct StreamFaults { // [SyncFileSsh.md#stream-faults]
  std::atomic<bool> read_failed{false};
  std::atomic<fsu::FileInfoResult> reason{fsu::FileInfoResult::OK};
};
using Faults = std::shared_ptr<StreamFaults>;
} // namespace

namespace sftp_backend { // [SyncFileSsh.md#webdav-dispatch]
#ifdef _UNIX
namespace {
constexpr size_t SFTP_BUFFER_SIZE =
    65536; // 64 KiB per request stays within what every SFTP server accepts
constexpr int WRITE_FLAGS = O_WRONLY | O_CREAT | O_TRUNC;
constexpr mode_t DIRECTORY_MODE =
    S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH;

bool failed(const wstring &message)
{
  log_error(message);
  return false;
}

CopyResult copy_failed(const wstring &message)
{
  log_error(message);
  return CopyResult::Error;
}

void listing_failed(
    const wstring &message,
    fsu::FileInfoResult reason = fsu::FileInfoResult::
        ErrorReadFileInfo) // [SyncFileSsh.md#listing-failure-is-reported]
{
  log_error(message);
  report_sync_refusal(message, reason);
}

fsu::FileInfoResult session_reason(
    const SftpConnection &connection) // [SyncFileSsh.md#failure-reason]
{
  if (connection.ssh() == nullptr || !ssh_is_connected(connection.ssh()))
    return fsu::FileInfoResult::ConnectionLost;
  switch (sftp_get_error(connection.sftp())) {
  case SSH_FX_NO_CONNECTION:
  case SSH_FX_CONNECTION_LOST:
    return fsu::FileInfoResult::ConnectionLost;
  case SSH_FX_PERMISSION_DENIED:
    return fsu::FileInfoResult::PermissionDenied;
  case SSH_FX_NO_SUCH_FILE:
  case SSH_FX_NO_SUCH_PATH:
    return fsu::FileInfoResult::FileNotExist;
  case SSH_FX_OP_UNSUPPORTED:
    return fsu::FileInfoResult::UnsupportedOperation;
  case SSH_FX_WRITE_PROTECT:
    return fsu::FileInfoResult::ReadOnlyFilesystem;
  default:
    return fsu::FileInfoResult::OK;
  }
}

CopyResult
noted(CopyResult result,
      const SftpConnection &connection) // [SyncFileSsh.md#failure-reason]
{
  if (result == CopyResult::Error)
    note_reason(session_reason(connection));
  return result;
}

std::optional<std::string> connect_to(
    const wstring &path, SftpConnection &connection,
    fsu::FileInfoResult *refusal = nullptr) // [SyncFileSsh.md#connect_to]
{
  const auto account = get_account_from_path(path);
  if (!account) {
    log_error(translation::translate("ssh_account_not_found_for") + path);
    return std::nullopt;
  }
  try {
    connection.connect(*account);
  } catch (const SshUnreachable &e) {
    log_warning(L"SSH: " +
                string_to_wstring(
                    e.what())); // [SyncFileSsh.md#unreachable-is-a-warning]
    note_reason(e.reason);
    if (refusal != nullptr)
      *refusal = e.reason;
    return std::nullopt;
  } catch (const RemoteFailure &e) {
    log_error(L"SSH: " + string_to_wstring(e.what()));
    note_reason(e.reason);
    if (refusal != nullptr && e.reason != fsu::FileInfoResult::UnknownError)
      *refusal = e.reason;
    return std::nullopt;
  } catch (const std::exception &e) {
    log_error(L"SSH: " + string_to_wstring(e.what()));
    return std::nullopt;
  }
  return get_remote_path(path);
}

bool remote_read_only(
    const SftpConnection &connection,
    std::string remote_path) // [SyncFileSsh.md#ssh_read_only_filesystem]
{
  for (;;) {
    if (const sftp_statvfs_t volume =
            sftp_statvfs(connection.sftp(), remote_path.c_str())) {
      const bool read_only = (volume->f_flag & SSH_FXE_STATVFS_ST_RDONLY) != 0;
      sftp_statvfs_free(volume);
      return read_only;
    }
    const std::size_t slash = remote_path.find_last_of('/');
    if (sftp_get_error(connection.sftp()) != SSH_FX_NO_SUCH_FILE ||
        slash == std::string::npos || remote_path.size() <= 1)
      return false;
    remote_path = slash == 0 ? "/" : remote_path.substr(0, slash);
  }
}

bool remote_full(
    const SftpConnection &connection,
    const std::string &remote_file) // [SyncFileSsh.md#failure-reason]
{
  if (connection.ssh() == nullptr || !ssh_is_connected(connection.ssh()))
    return false;
  const std::string directory = remote_file.substr(
      0, std::max<std::size_t>(remote_file.find_last_of('/'), 1));
  const sftp_statvfs_t volume =
      sftp_statvfs(connection.sftp(), directory.c_str());
  if (volume == nullptr)
    return false;
  const bool full = volume->f_blocks > 0 &&
                    volume->f_bavail * volume->f_frsize < SFTP_BUFFER_SIZE;
  sftp_statvfs_free(volume);
  return full;
}

fsu::FileInfoResult
removal_refusal(const wstring &path, int (*remove)(sftp_session, const char *),
                const char *message_id) // [SyncFileSsh.md#removal-refusal]
{
  SftpConnection connection;
  fsu::FileInfoResult no_connection = fsu::FileInfoResult::ErrorWriteFileInfo;
  const auto remote_path = connect_to(path, connection, &no_connection);
  if (!remote_path)
    return no_connection;
  if (remove(connection.sftp(), remote_path->c_str()) == SSH_OK)
    return fsu::FileInfoResult::OK;
  const int refusal = sftp_get_error(connection.sftp());
  if (refusal == SSH_FX_NO_SUCH_FILE)
    return fsu::FileInfoResult::FileNotExist;
  log_error(translation::translate(message_id) +
            string_to_wstring(*remote_path));
  if (refusal == SSH_FX_PERMISSION_DENIED)
    return fsu::FileInfoResult::PermissionDenied;
  const bool read_only =
      refusal == SSH_FX_WRITE_PROTECT ||
      remote_read_only(
          connection,
          *remote_path); // [SyncFileSsh.md#ssh_read_only_filesystem]
  return read_only ? fsu::FileInfoResult::ReadOnlyFilesystem
                   : fsu::FileInfoResult::ErrorWriteFileInfo;
}

constexpr size_t REQUESTS_IN_FLIGHT = 16; // [SyncFileSsh.md#pipelined-requests]

class ReadPipeline { // [SyncFileSsh.md#pipelined-requests]
  sftp_file file_;
  std::deque<sftp_aio> pending_;
  bool eof_ = false;
  uint64_t unrequested_; // [SyncFileSsh.md#segments]
  bool fill()
  {
    while (!eof_ && unrequested_ > 0 && pending_.size() < REQUESTS_IN_FLIGHT) {
      const size_t wanted = static_cast<size_t>(
          std::min<uint64_t>(SFTP_BUFFER_SIZE, unrequested_));
      sftp_aio aio = nullptr;
      if (sftp_aio_begin_read(file_, wanted, &aio) < 0)
        return false;
      pending_.push_back(aio);
      unrequested_ -= wanted;
    }
    return true;
  }

public:
  explicit ReadPipeline(sftp_file file,
                        uint64_t bytes = std::numeric_limits<uint64_t>::max())
      : file_(file), unrequested_(bytes)
  {
  }
  ~ReadPipeline()
  {
    for (sftp_aio aio : pending_)
      sftp_aio_free(aio);
  }
  ReadPipeline(const ReadPipeline &) = delete;
  ReadPipeline &operator=(const ReadPipeline &) = delete;
  ssize_t next(
      std::vector<char> &
          buffer) // bytes of the next block in order, 0 at the end, negative on error
  {
    if (!fill())
      return -1;
    if (pending_.empty())
      return 0;
    const ssize_t n =
        sftp_aio_wait_read(&pending_.front(), buffer.data(), buffer.size());
    pending_.pop_front();
    eof_ = eof_ || n == 0;
    return n;
  }
};

class WritePipeline { // [SyncFileSsh.md#pipelined-requests]
  sftp_file file_;
  std::deque<sftp_aio> pending_;
  std::deque<std::vector<char>>
      blocks_; // the data of a request must stay until its answer arrived
  bool drain_one()
  {
    const ssize_t n = sftp_aio_wait_write(&pending_.front());
    pending_.pop_front();
    blocks_.pop_front();
    return n >= 0;
  }

public:
  explicit WritePipeline(sftp_file file) : file_(file) {}
  ~WritePipeline()
  {
    for (sftp_aio aio : pending_)
      sftp_aio_free(aio);
  }
  WritePipeline(const WritePipeline &) = delete;
  WritePipeline &operator=(const WritePipeline &) = delete;
  bool write(std::vector<char> block)
  {
    if (pending_.size() >= REQUESTS_IN_FLIGHT && !drain_one())
      return false;
    blocks_.push_back(std::move(block));
    for (size_t done = 0;
         done < blocks_.back().size();) { // [SyncFileSsh.md#short-write]
      sftp_aio aio = nullptr;
      const ssize_t n =
          sftp_aio_begin_write(file_, blocks_.back().data() + done,
                               blocks_.back().size() - done, &aio);
      if (n < 0)
        return false;
      pending_.push_back(aio);
      done += static_cast<size_t>(n);
      if (done < blocks_.back().size())
        blocks_.push_back(blocks_.back()); // keep one block per request alive
    }
    return true;
  }
  bool finish()
  {
    while (!pending_.empty())
      if (!drain_one())
        return false;
    return true;
  }
};

CopyResult download(sftp_file remote_file, std::ofstream &local_file)
{
  std::vector<char> buffer(SFTP_BUFFER_SIZE);
  ReadPipeline reads(remote_file);
  ssize_t bytes_read;
  uint64_t copied = 0;
  while ((bytes_read = reads.next(buffer)) > 0) {
    if (Synchronize::stopping())
      return CopyResult::Stopped;
    if (!local_file.write(buffer.data(), bytes_read))
      return copy_failed(translation::translate("local_file_write_error"));
    report_transferred(copied += static_cast<uint64_t>(bytes_read));
  }
  return bytes_read < 0
             ? copy_failed(translation::translate("remote_file_read_error"))
             : CopyResult::OK;
}

CopyResult upload(std::ifstream &local_file, sftp_file remote_file)
{
  std::vector<char> buffer(SFTP_BUFFER_SIZE);
  WritePipeline writes(remote_file);
  uint64_t copied = 0;
  while (local_file.read(buffer.data(), buffer.size()) ||
         local_file.gcount() > 0) {
    if (Synchronize::stopping())
      return CopyResult::Stopped;
    if (!writes.write(std::vector<char>(buffer.begin(),
                                        buffer.begin() + local_file.gcount())))
      return copy_failed(translation::translate("remote_file_write_error"));
    report_transferred(copied += static_cast<uint64_t>(local_file.gcount()));
  }
  if (local_file.bad())
    return copy_failed(translation::translate("local_file_read_error"));
  return writes.finish()
             ? CopyResult::OK
             : copy_failed(translation::translate("remote_file_write_error"));
}

CopyResult transfer(sftp_file src_file, sftp_file dest_file)
{
  std::vector<char> buffer(SFTP_BUFFER_SIZE);
  ReadPipeline reads(src_file);
  WritePipeline writes(dest_file);
  ssize_t bytes_read;
  uint64_t copied = 0;
  while ((bytes_read = reads.next(buffer)) > 0) {
    if (Synchronize::stopping())
      return CopyResult::Stopped;
    if (!writes.write(
            std::vector<char>(buffer.begin(), buffer.begin() + bytes_read)))
      return copy_failed(translation::translate("target_file_write_error"));
    report_transferred(copied += static_cast<uint64_t>(bytes_read));
  }
  if (bytes_read < 0)
    return copy_failed(translation::translate("source_file_read_error"));
  return writes.finish()
             ? CopyResult::OK
             : copy_failed(translation::translate("target_file_write_error"));
}

bool upload_segment(std::istream &local_file, sftp_file remote_file,
                    const Segment &segment,
                    const Progress &progress) // [SyncFileSsh.md#segments]
{
  local_file.clear();
  if (!local_file.seekg(static_cast<std::streamoff>(segment.offset)) ||
      sftp_seek64(remote_file, segment.offset) != SSH_OK)
    return false;
  std::vector<char> buffer(SFTP_BUFFER_SIZE);
  WritePipeline writes(remote_file);
  for (uint64_t left = segment.size; left > 0;) {
    if (Synchronize::stopping())
      return false;
    local_file.read(
        buffer.data(),
        static_cast<std::streamsize>(std::min<uint64_t>(buffer.size(), left)));
    const auto read = static_cast<uint64_t>(local_file.gcount());
    if (read == 0 ||
        !writes.write(std::vector<char>(buffer.begin(), buffer.begin() + read)))
      return false;
    left -= read;
    progress(read);
    transfer_limit::spend(read); // [TransferLimit.md#spend]
  }
  return writes.finish();
}

bool download_segment(sftp_file remote_file, std::fstream &local_file,
                      const Segment &segment,
                      const Progress &progress) // [SyncFileSsh.md#segments]
{
  if (sftp_seek64(remote_file, segment.offset) != SSH_OK ||
      !local_file.seekp(static_cast<std::streamoff>(segment.offset)))
    return false;
  std::vector<char> buffer(SFTP_BUFFER_SIZE);
  ReadPipeline reads(remote_file, segment.size);
  uint64_t left = segment.size;
  for (ssize_t read; left > 0 && (read = reads.next(buffer)) > 0;) {
    const auto wanted = std::min<uint64_t>(SFTP_BUFFER_SIZE, left);
    if (Synchronize::stopping() || static_cast<uint64_t>(read) != wanted ||
        !local_file.write(buffer.data(), read)) // [SyncFileSsh.md#short-read]
      return false;
    left -= wanted;
    progress(wanted);
    transfer_limit::spend(wanted); // [TransferLimit.md#spend]
  }
  return left == 0 && static_cast<bool>(local_file.flush());
}

struct HelperStream { // [SyncFileSsh.md#helper-stream]
  LogContext context;
  SftpConnection connection;
  SftpFile remote{nullptr, sftp_close};
  std::fstream local;
  explicit HelperStream(const LogContext::Text &text) : context(text) {}
  bool open(const wstring &remote_place, const std::string &remote_path,
            int remote_flags, const wstring &local_path,
            std::ios::openmode local_mode)
  {
    std::optional<std::string> reached = connect_to(remote_place, connection);
    if (!reached)
      return false;
    remote = connection.open(remote_path, remote_flags, 0);
    local.open(std::filesystem::path(local_path), local_mode);
    return remote != nullptr && local.is_open();
  }
};

bool helped(bool moved, const SftpConnection &connection,
            StreamFaults &faults) // [SyncFileSsh.md#stream-faults]
{
  if (!moved && !Synchronize::stopping())
    if (const fsu::FileInfoResult reason = session_reason(connection);
        reason != fsu::FileInfoResult::OK)
      faults.reason = reason;
  return moved;
}

std::function<Stream()> upload_helper(const wstring &src, const wstring &dest,
                                      const std::string &remote_path,
                                      const Faults &faults)
{
  return [src, dest, remote_path, faults,
          text = LogContext::of_thread()]() -> Stream {
    auto stream = std::make_unique<HelperStream>(text);
    if (!stream->open(dest, remote_path, O_WRONLY, src,
                      std::ios::in | std::ios::binary))
      return {};
    return [stream = std::move(stream), faults](const Segment &segment,
                                                const Progress &progress) {
      return helped(upload_segment(stream->local, stream->remote.get(), segment,
                                   progress),
                    stream->connection, *faults);
    };
  };
}

std::function<Stream()> download_helper(const wstring &src,
                                        const std::string &remote_path,
                                        const wstring &part,
                                        const Faults &faults)
{
  return [src, remote_path, part, faults,
          text = LogContext::of_thread()]() -> Stream {
    auto stream = std::make_unique<HelperStream>(text);
    if (!stream->open(src, remote_path, O_RDONLY, part,
                      std::ios::in | std::ios::out | std::ios::binary))
      return {};
    return [stream = std::move(stream), faults](const Segment &segment,
                                                const Progress &progress) {
      return helped(download_segment(stream->remote.get(), stream->local,
                                     segment, progress),
                    stream->connection, *faults);
    };
  };
}

bool relay_segment(sftp_file src_file, sftp_file dest_file,
                   const Segment &segment, const Progress &progress,
                   std::atomic<bool> &read_failed) // [SyncFileSsh.md#relay]
{
  if (sftp_seek64(src_file, segment.offset) != SSH_OK ||
      sftp_seek64(dest_file, segment.offset) != SSH_OK)
    return false;
  std::vector<char> buffer(SFTP_BUFFER_SIZE);
  ReadPipeline reads(src_file, segment.size);
  WritePipeline writes(dest_file);
  uint64_t left = segment.size;
  for (ssize_t read; left > 0 && (read = reads.next(buffer)) > 0;) {
    const auto wanted = std::min<uint64_t>(SFTP_BUFFER_SIZE, left);
    if (Synchronize::stopping())
      return false;
    if (static_cast<uint64_t>(read) != wanted) // [SyncFileSsh.md#short-read]
      break;
    if (!writes.write(std::vector<char>(buffer.begin(), buffer.begin() + read)))
      return false;
    left -= wanted;
    progress(wanted);
    transfer_limit::spend(wanted); // [TransferLimit.md#spend]
  }
  read_failed = read_failed || left > 0;
  return left == 0 && writes.finish();
}

struct RelayStream { // [SyncFileSsh.md#relay]
  LogContext context;
  SftpConnection source, target;
  SftpFile from{nullptr, sftp_close}, to{nullptr, sftp_close};
  explicit RelayStream(const LogContext::Text &text) : context(text) {}
  bool open(const wstring &src, const wstring &dest,
            const std::string &write_path)
  {
    const std::optional<std::string> src_path = connect_to(src, source);
    if (!src_path || !connect_to(dest, target))
      return false;
    from = source.open(*src_path, O_RDONLY, 0);
    to = target.open(write_path, O_WRONLY, 0);
    return from != nullptr && to != nullptr;
  }
};

std::function<Stream()> relay_helper(const wstring &src, const wstring &dest,
                                     const std::string &write_path,
                                     const Faults &faults)
{
  return [src, dest, write_path, faults,
          text = LogContext::of_thread()]() -> Stream {
    auto stream = std::make_unique<RelayStream>(text);
    if (!stream->open(src, dest, write_path))
      return {};
    return [stream = std::move(stream), faults](const Segment &segment,
                                                const Progress &progress) {
      const bool moved = relay_segment(stream->from.get(), stream->to.get(),
                                       segment, progress, faults->read_failed);
      helped(moved, stream->source, *faults);
      return helped(moved, stream->target, *faults);
    };
  };
}

CopyResult in_segments(uint64_t size, const Segmenting &segmenting,
                       const OwnStream &own,
                       const std::function<const char *()> &failure)
{
  if (segments_done(size, segmenting, own))
    return CopyResult::OK;
  return Synchronize::stopping()
             ? CopyResult::Stopped
             : copy_failed(translation::translate(failure()));
}

CopyResult
download_in_segments(Segmenting segmenting, const wstring &src,
                     const std::string &remote_path, sftp_file remote_file,
                     uint64_t size,
                     const wstring &dest) // [SyncFileSsh.md#segmented-download]
{
  PartFile part(dest, size);
  if (!part.open())
    return copy_failed(translation::translate("local_file_open_error") + dest);
  const Faults faults = std::make_shared<StreamFaults>();
  segmenting.helpers.open =
      download_helper(src, remote_path, part.path().wstring(), faults);
  CopyResult result = in_segments(
      size, segmenting,
      [&](const Segment &segment, const Progress &progress) {
        return download_segment(remote_file, part.file(), segment, progress);
      },
      [] { return "remote_file_read_error"; });
  note_reason(faults->reason); // [SyncFileSsh.md#stream-faults]
  if (result == CopyResult::OK && !part.publish(dest))
    result = copy_failed(translation::translate("local_file_write_error"));
  return result;
}

CopyResult
upload_in_segments(Segmenting segmenting, const wstring &src,
                   std::ifstream &local_file, const wstring &dest,
                   const SftpConnection &connection,
                   const std::string &remote_path, sftp_file remote_file,
                   uint64_t size) // [SyncFileSsh.md#segmented-upload]
{
  const Faults faults = std::make_shared<StreamFaults>();
  segmenting.helpers.open = upload_helper(src, dest, remote_path, faults);
  const CopyResult result = in_segments(
      size, segmenting,
      [&](const Segment &segment, const Progress &progress) {
        return upload_segment(local_file, remote_file, segment, progress);
      },
      [] { return "remote_file_write_error"; });
  note_reason(faults->reason); // [SyncFileSsh.md#stream-faults]
  if (result != CopyResult::OK)
    return result;
  const SftpAttributes written = connection.stat(remote_path);
  return written && written->size == size
             ? CopyResult::OK
             : copy_failed(translation::translate("remote_file_write_error"));
}

CopyResult relay_in_segments(Segmenting segmenting, const wstring &src,
                             sftp_file src_file, const wstring &dest,
                             const SftpConnection &target,
                             const std::string &write_path, sftp_file dest_file,
                             uint64_t size) // [SyncFileSsh.md#relay]
{
  const Faults faults = std::make_shared<StreamFaults>();
  segmenting.helpers.open = relay_helper(src, dest, write_path, faults);
  const CopyResult result = in_segments(
      size, segmenting,
      [&](const Segment &segment, const Progress &progress) {
        return relay_segment(src_file, dest_file, segment, progress,
                             faults->read_failed);
      },
      [&faults] {
        return faults->read_failed ? "source_file_read_error"
                                   : "target_file_write_error";
      });
  note_reason(faults->reason); // [SyncFileSsh.md#stream-faults]
  if (result != CopyResult::OK)
    return result;
  const SftpAttributes written = target.stat(write_path);
  return written && written->size == size
             ? CopyResult::OK
             : copy_failed(translation::translate("target_file_write_error"));
}

constexpr uint32_t PERMISSION_BITS =
    0777; // [SyncFileSsh.md#copy-from-ssh-keeps-the-permissions]

void keep_local_permissions(
    const wstring &local_path,
    uint32_t
        permissions) // [SyncFileSsh.md#copy-from-ssh-keeps-the-permissions]
{
  std::error_code ec;
  std::filesystem::permissions(
      local_path,
      static_cast<std::filesystem::perms>(permissions & PERMISSION_BITS), ec);
  if (ec)
    log_error(translation::translate("file_attributes_change"), local_path,
              string_to_wstring(ec.message()));
}

std::optional<uint32_t> local_permissions_of(
    const wstring &path) // [SyncFileSsh.md#upload-keeps-the-permissions]
{
  std::error_code ec;
  const auto status = std::filesystem::status(path, ec);
  if (ec)
    return std::nullopt;
  return static_cast<uint32_t>(status.permissions()) & PERMISSION_BITS;
}

bool keep_remote_permissions(
    const SftpConnection &connection, const std::string &remote_path,
    uint32_t
        permissions) // [SyncFileSsh.md#copy-from-ssh-keeps-the-permissions]
{
  sftp_attributes_struct attributes{};
  attributes.flags = SSH_FILEXFER_ATTR_PERMISSIONS;
  attributes.permissions =
      (permissions & PERMISSION_BITS) |
      S_IWUSR; // [SyncFileSsh.md#remote-target-stays-writable]
  if (sftp_setstat(connection.sftp(), remote_path.c_str(), &attributes) ==
      SSH_OK)
    return true;
  log_error(translation::translate("file_attributes_change"),
            string_to_wstring(remote_path),
            string_to_wstring(connection.error()));
  return false;
}

SftpFile
open_for_write(const SftpConnection &connection, const std::string &remote_path,
               mode_t mode) // [SyncFileSsh.md#read-only-target-made-writable]
{
  SftpFile file = connection.open(remote_path, WRITE_FLAGS, mode);
  if (!file)
    note_reason(session_reason(
        connection)); // [SyncFileSsh.md#failure-reason] before the questions below overwrite the answer
  if (file || sftp_get_error(connection.sftp()) != SSH_FX_PERMISSION_DENIED)
    return file;
  const SftpAttributes attributes = connection.stat(remote_path);
  if (!attributes)
    return file;
  keep_remote_permissions(connection, remote_path, attributes->permissions);
  SftpFile writable = connection.open(remote_path, WRITE_FLAGS, mode);
  if (!writable)
    note_reason(session_reason(connection));
  return writable;
}

bool keep_remote_time(
    const SftpConnection &connection, const std::string &remote_path,
    std::time_t mtime) // [SyncFileSsh.md#transfer-keeps-the-modification-time]
{
  sftp_attributes_struct attributes{};
  attributes.flags = SSH_FILEXFER_ATTR_ACMODTIME;
  attributes.atime = static_cast<uint32_t>(mtime);
  attributes.mtime = static_cast<uint32_t>(mtime);
  if (sftp_setstat(connection.sftp(), remote_path.c_str(), &attributes) ==
      SSH_OK)
    return true;
  log_error(translation::translate("file_time_not_settable"),
            string_to_wstring(remote_path));
  return false;
}

bool writes_through_part(const wstring &dest) // [SyncFileSsh.md#part-files]
{
  const auto account = get_account_from_path(dest);
  return account && !account->host_key().empty();
}

CopyResult publish_part(const SftpConnection &connection,
                        const std::string &part, const std::string &final_path,
                        CopyResult result) // [SyncFileSsh.md#part-files]
{
  if (result != CopyResult::OK) {
    sftp_unlink(connection.sftp(), part.c_str());
    return result;
  }
  if (sftp_rename(connection.sftp(), part.c_str(), final_path.c_str()) ==
      SSH_OK)
    return result;
  sftp_unlink(
      connection.sftp(),
      final_path
          .c_str()); // SFTP version 3 refuses to rename onto an existing file
  if (sftp_rename(connection.sftp(), part.c_str(), final_path.c_str()) ==
      SSH_OK)
    return result;
  sftp_unlink(connection.sftp(), part.c_str());
  return copy_failed(translation::translate("remote_rename_error") +
                     string_to_wstring(part) + L" -> " +
                     string_to_wstring(final_path));
}

SshDirEntry to_dir_entry(const sftp_attributes_struct &attr)
{
  SshDirEntry entry;
  entry.name = string_to_wstring(attr.name);
  entry.is_directory = attr.type == SSH_FILEXFER_TYPE_DIRECTORY;
  entry.is_regular_file = attr.type == SSH_FILEXFER_TYPE_REGULAR;
  entry.is_symlink = attr.type == SSH_FILEXFER_TYPE_SYMLINK;
  entry.size = attr.size;
  return entry;
}
} // namespace

CopyResult copy_ssh_to_fs(const wstring &src, const wstring &dest)
{
  log_debug(L"copy_ssh_to_fs: " + src + L" -> " + dest);
  SftpConnection connection;
  const auto remote_path = connect_to(src, connection);
  if (!remote_path)
    return CopyResult::Error;
  const SftpFile remote_file = connection.open(*remote_path, O_RDONLY, 0);
  if (!remote_file)
    return noted(copy_failed(translation::translate("remote_file_open_error") +
                             string_to_wstring(*remote_path)),
                 connection);
  const SftpAttributes attributes = connection.stat(*remote_path);
  const Segmenting segmenting = segmenting_for(src);
  CopyResult result = CopyResult::Error;
  if (attributes && segmenting.wanted(attributes->size)) {
    result =
        noted(download_in_segments(segmenting, src, *remote_path,
                                   remote_file.get(), attributes->size, dest),
              connection); // [SyncFileSsh.md#segmented-download]
  } else {
    std::ofstream local_file(
        std::filesystem::path(dest),
        std::ios::binary); // [SyncFileSsh.md#wide-file-names]
    if (!local_file.is_open())
      return copy_failed(translation::translate("local_file_open_error") +
                         dest);
    result = noted(download(remote_file.get(), local_file), connection);
  }
  if (result == CopyResult::OK &&
      attributes) { // [SyncFileSsh.md#transfer-keeps-the-modification-time]
    keep_local_permissions(dest, attributes->permissions);
    keep_local_time(dest, attributes->mtime);
  }
  return result;
}

CopyResult copy_ssh_to_ssh(const wstring &src, const wstring &dest)
{
  log_debug(L"copy_ssh_to_ssh: " + src + L" -> " + dest);
  SftpConnection source, target;
  const auto src_path = connect_to(src, source);
  if (!src_path)
    return CopyResult::Error;
  const auto dest_path = connect_to(dest, target);
  if (!dest_path)
    return CopyResult::Error;
  const SftpFile src_file = source.open(*src_path, O_RDONLY, 0);
  if (!src_file)
    return noted(copy_failed(translation::translate("source_file_open_error") +
                             string_to_wstring(*src_path)),
                 source);
  const SftpAttributes attributes = source.stat(*src_path);
  const bool through_part = writes_through_part(dest);
  const std::string write_path =
      through_part ? *dest_path + wstring_to_string(PART_SUFFIX) : *dest_path;
  CopyResult result = CopyResult::Error;
  {
    const SftpFile dest_file = open_for_write(
        target, write_path, S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH);
    if (!dest_file)
      return copy_failed(translation::translate("target_file_open_error") +
                         string_to_wstring(write_path));
    target_kept = through_part; // [SyncFileSsh.md#target-kept]
    const Segmenting segmenting = segmenting_between(src, dest);
    result =
        noted(noted(attributes && segmenting.wanted(attributes->size)
                        ? relay_in_segments(segmenting, src, src_file.get(),
                                            dest, target, write_path,
                                            dest_file.get(), attributes->size)
                        : transfer(src_file.get(), dest_file.get()),
                    source),
              target);
    if (result == CopyResult::Error && remote_full(target, write_path))
      note_reason(fsu::FileInfoResult::RemoteStorageFull);
  }
  bool time_kept = true, rights_kept = true;
  if (result == CopyResult::OK &&
      attributes) { // [SyncFileSsh.md#transfer-keeps-the-modification-time]
    rights_kept =
        keep_remote_permissions(target, write_path, attributes->permissions);
    time_kept = keep_remote_time(target, write_path, attributes->mtime);
  }
  const CopyResult outcome =
      through_part ? publish_part(target, write_path, *dest_path, result)
                   : result;
  if (outcome == CopyResult::OK) // [SyncFileSsh.md#unkept-is-reported]
    report_unkept(dest, time_kept, rights_kept);
  return outcome;
}

CopyResult copy_fs_to_ssh(const wstring &src, const wstring &dest)
{
  log_debug(L"copy_fs_to_ssh: " + src + L" -> " + dest);
  std::ifstream local_file(
      std::filesystem::path(src),
      std::ios::binary); // [SyncFileSsh.md#wide-file-names]
  if (!local_file.is_open())
    return copy_failed(translation::translate("local_file_open_error") + src);
  SftpConnection connection;
  const auto final_path = connect_to(dest, connection);
  if (!final_path)
    return CopyResult::Error;
  const Segmenting segmenting = segmenting_for(dest);
  const uint64_t size = local_size_of(src);
  const bool in_pieces = segmenting.wanted(size);
  const bool through_part = writes_through_part(dest);
  const std::string remote_path =
      through_part ? *final_path + wstring_to_string(PART_SUFFIX) : *final_path;
  CopyResult result = CopyResult::Error;
  {
    const SftpFile remote_file =
        open_for_write(connection, remote_path, S_IRUSR | S_IWUSR);
    if (!remote_file)
      return copy_failed(
          translation::translate("remote_file_open_write_error") +
          string_to_wstring(remote_path));
    target_kept = through_part; // [SyncFileSsh.md#target-kept]
    result = noted(in_pieces ? upload_in_segments(segmenting, src, local_file,
                                                  dest, connection, remote_path,
                                                  remote_file.get(), size)
                             : upload(local_file, remote_file.get()),
                   connection);
    if (result == CopyResult::Error && remote_full(connection, remote_path))
      note_reason(fsu::FileInfoResult::RemoteStorageFull);
  }
  bool time_kept = true, rights_kept = true;
  if (result ==
      CopyResult::OK) { // [SyncFileSsh.md#transfer-keeps-the-modification-time]
    if (const auto permissions = local_permissions_of(
            src)) // [SyncFileSsh.md#upload-keeps-the-permissions]
      rights_kept =
          keep_remote_permissions(connection, remote_path, *permissions);
    time_kept = keep_remote_time(connection, remote_path, local_time_of(src));
  }
  const CopyResult outcome =
      through_part ? publish_part(connection, remote_path, *final_path, result)
                   : result;
  if (outcome == CopyResult::OK) // [SyncFileSsh.md#unkept-is-reported]
    report_unkept(dest, time_kept, rights_kept);
  return outcome;
}

bool ssh_exists(const std::wstring &path)
{
  log_debug(L"ssh_exists: " + path);
  SftpConnection connection;
  const auto remote_path = connect_to(path, connection);
  return remote_path && connection.stat(*remote_path) != nullptr;
}

bool ssh_is_directory(const std::wstring &path)
{
  log_debug(L"ssh_is_directory: " + path);
#ifdef _TEST
  ++ssh_is_directory_call_count;
#endif
  SftpConnection connection;
  const auto remote_path = connect_to(path, connection);
  if (!remote_path)
    return false;
  const auto attr = connection.stat(*remote_path);
  return attr && attr->type == SSH_FILEXFER_TYPE_DIRECTORY;
}

bool ssh_mkdir(const std::wstring &path)
{
  log_debug(L"ssh_mkdir: " + path);
  SftpConnection connection;
  const auto remote_path = connect_to(path, connection);
  if (!remote_path)
    return false;
  if (sftp_mkdir(connection.sftp(), remote_path->c_str(), DIRECTORY_MODE) ==
      SSH_OK)
    return true;
  if (const fsu::FileInfoResult reason = session_reason(connection);
      reason !=
      fsu::FileInfoResult::
          FileNotExist) // [SyncFileSsh.md#failure-reason] libssh asks for the directory after a failure, and "not there" is the answer to that
    note_reason(reason);
  return failed(translation::translate("remote_dir_create_error") +
                string_to_wstring(*remote_path));
}

bool ssh_read_only_filesystem(
    const std::wstring &path) // [SyncFileSsh.md#ssh_read_only_filesystem]
{
  SftpConnection connection;
  const auto remote_path = connect_to(path, connection);
  return remote_path && remote_read_only(connection, *remote_path);
}

std::optional<uint64_t>
ssh_room_for(const std::wstring &file,
             bool old_file_stays) // [SyncFileSsh.md#ssh_room_for]
{
  SftpConnection connection;
  const auto remote_path = connect_to(file, connection);
  if (!remote_path)
    return std::nullopt;
  const std::string directory = remote_path->substr(
      0, std::max<std::size_t>(remote_path->find_last_of('/'), 1));
  const sftp_statvfs_t volume =
      sftp_statvfs(connection.sftp(), directory.c_str());
  if (volume == nullptr)
    return std::nullopt;
  const uint64_t size = volume->f_blocks,
                 available = volume->f_bavail * volume->f_frsize;
  sftp_statvfs_free(volume);
  if (size == 0)
    return std::nullopt;
  const SftpAttributes old_file =
      old_file_stays || writes_through_part(file)
          ? SftpAttributes(nullptr, sftp_attributes_free)
          : connection.stat(*remote_path);
  return available + (old_file ? old_file->size : 0);
}

fsu::FileInfoResult
ssh_remove_refusal(const std::wstring &path) // [SyncFileSsh.md#removal-refusal]
{
  log_debug(L"ssh_remove_file: " + path);
  return removal_refusal(path, sftp_unlink, "remote_file_delete_error");
}

fsu::FileInfoResult
ssh_rmdir_refusal(const std::wstring &path) // [SyncFileSsh.md#ssh_rmdir]
{
  log_debug(L"ssh_rmdir: " + path);
  return removal_refusal(path, sftp_rmdir, "remote_dir_delete_error");
}

bool ssh_rename(const std::wstring &from,
                const std::wstring &to) // [SyncFileSsh.md#ssh_rename]
{
  log_debug(L"ssh_rename: " + from + L" -> " + to);
  SftpConnection connection;
  const auto remote_from = connect_to(from, connection);
  if (!remote_from)
    return false;
  const std::string remote_to = win_to_sftp_path(get_remote_path(to));
  if (sftp_rename(connection.sftp(), remote_from->c_str(), remote_to.c_str()) !=
      SSH_OK)
    return failed(translation::translate("remote_rename_error") +
                  string_to_wstring(*remote_from) + L" -> " +
                  string_to_wstring(remote_to));
  return true;
}

std::vector<SshDirEntry> ssh_list_dir(const std::wstring &path)
{
  log_debug(L"ssh_list_dir: " + path);
  std::vector<SshDirEntry> entries;
  SftpConnection connection;
  fsu::FileInfoResult refusal = fsu::FileInfoResult::ErrorReadFileInfo;
  const auto remote_path = connect_to(path, connection, &refusal);
  if (!remote_path) {
    listing_failed(translation::translate("remote_dir_open_error") + path +
                       L" (" + fsu::make_error_message(refusal) + L")",
                   refusal); // [SyncFileSsh.md#listing-failure-is-reported]
    return entries;
  }
  const SftpDir dir = connection.open_dir(*remote_path);
  if (!dir) {
    listing_failed(translation::translate("remote_dir_open_error") +
                   string_to_wstring(*remote_path));
    return entries;
  }
  while (const auto attr = connection.read_dir(dir.get()))
    if (listed(attr->name, *remote_path))
      entries.push_back(to_dir_entry(*attr));
  if (!sftp_dir_eof(dir.get())) // [SyncFileSsh.md#readdir-eof-vs-error]
    listing_failed(translation::translate("remote_dir_read_incomplete") +
                   string_to_wstring(*remote_path) + L" - " +
                   string_to_wstring(connection.error()));
  return entries;
}

static SshLink
link_of(const SftpConnection &connection, const std::string &remote_path,
        const sftp_attributes_struct &entry) // [SyncFileSsh.md#links]
{
  if (entry.type != SSH_FILEXFER_TYPE_SYMLINK)
    return {true,  false, entry.type == SSH_FILEXFER_TYPE_DIRECTORY,
            false, {},    true};
  char *text = sftp_readlink(connection.sftp(), remote_path.c_str());
  const SftpAttributes target = connection.stat(remote_path);
  SshLink link{true,
               true,
               false,
               target && target->type == SSH_FILEXFER_TYPE_DIRECTORY,
               string_to_wstring(text != nullptr ? text : ""),
               target != nullptr};
  ssh_string_free_char(text);
  return link;
}

std::optional<std::wstring>
ssh_real_path(const std::wstring &path) // [SyncFileSsh.md#real-path]
{
  SftpConnection connection;
  const auto remote_path = connect_to(path, connection);
  if (!remote_path || !connection.stat(*remote_path))
    return std::nullopt;
  char *resolved =
      sftp_canonicalize_path(connection.sftp(), remote_path->c_str());
  const std::optional<std::wstring> answer =
      resolved != nullptr
          ? std::optional<std::wstring>(string_to_wstring(resolved))
          : std::nullopt;
  ssh_string_free_char(resolved);
  return answer;
}

std::optional<SshLink>
ssh_link_info(const std::wstring &path) // [SyncFileSsh.md#links]
{
  SftpConnection connection;
  const auto remote_path = connect_to(path, connection);
  if (!remote_path)
    return std::nullopt;
  const SftpAttributes entry(
      sftp_lstat(connection.sftp(), remote_path->c_str()),
      sftp_attributes_free);
  if (entry)
    return link_of(connection, *remote_path, *entry);
  return sftp_get_error(connection.sftp()) == SSH_FX_NO_SUCH_FILE
             ? std::optional<SshLink>(SshLink{})
             : std::nullopt;
}

static bool takes_files(const SftpConnection &connection,
                        const std::string &at) // [SyncFileSsh.md#links-refused]
{
  const bool created = static_cast<bool>(
      connection.open(at, O_WRONLY | O_CREAT | O_EXCL, S_IRUSR | S_IWUSR));
  if (created)
    sftp_unlink(connection.sftp(), at.c_str());
  return created;
}

fsu::FileInfoResult
ssh_create_link(const std::wstring &text,
                const std::wstring &at) // [SyncFileSsh.md#links]
{
  SftpConnection connection;
  const auto remote_path = connect_to(at, connection);
  if (!remote_path)
    return fsu::FileInfoResult::ErrorWriteFileInfo;
  if (sftp_symlink(connection.sftp(), util::wstring_to_string(text).c_str(),
                   remote_path->c_str()) == SSH_OK)
    return fsu::FileInfoResult::OK;
  const int refusal = sftp_get_error(connection.sftp());
  log_debug(L"ssh_create_link: " + at + L" - " +
            string_to_wstring(connection.error()));
  if (refusal == SSH_FX_OP_UNSUPPORTED) // [SyncFileSsh.md#links]
    return fsu::FileInfoResult::LinksNotSupported;
  if (refusal == SSH_FX_PERMISSION_DENIED) // [SyncFileSsh.md#links-refused]
    return takes_files(connection, *remote_path)
               ? fsu::FileInfoResult::LinksNotSupported
               : fsu::FileInfoResult::PermissionDenied;
  if (refusal == SSH_FX_NO_SUCH_FILE)
    return fsu::FileInfoResult::FileNotExist;
  return remote_read_only(connection, *remote_path)
             ? fsu::FileInfoResult::ReadOnlyFilesystem
             : fsu::FileInfoResult::ErrorWriteFileInfo;
}
#else
#ifdef _WIN32
namespace {
constexpr size_t LIBSSH2_BLOCK = 65536; // [SyncFileSsh.md#segments-windows]

bool download_segment(
    LIBSSH2_SFTP_HANDLE *remote_file, std::fstream &local_file,
    const Segment &segment,
    const Progress &progress) // [SyncFileSsh.md#segments-windows]
{
  local_file.clear();
  if (!local_file.seekp(static_cast<std::streamoff>(segment.offset)))
    return false;
  libssh2_sftp_seek64(remote_file, segment.offset);
  std::vector<char> buffer(LIBSSH2_BLOCK);
  for (uint64_t left = segment.size; left > 0;) {
    if (Synchronize::stopping())
      return false;
    const ssize_t read = libssh2_sftp_read(
        remote_file, buffer.data(),
        static_cast<size_t>(std::min<uint64_t>(buffer.size(), left)));
    if (read <= 0 || !local_file.write(buffer.data(), read))
      return false;
    left -= static_cast<uint64_t>(read);
    progress(static_cast<uint64_t>(read));
    transfer_limit::spend(
        static_cast<uint64_t>(read)); // [TransferLimit.md#spend]
  }
  return static_cast<bool>(local_file.flush());
}

bool upload_segment(
    std::istream &local_file, LIBSSH2_SFTP_HANDLE *remote_file,
    const Segment &segment,
    const Progress &progress) // [SyncFileSsh.md#segments-windows]
{
  local_file.clear();
  if (!local_file.seekg(static_cast<std::streamoff>(segment.offset)))
    return false;
  libssh2_sftp_seek64(remote_file, segment.offset);
  std::vector<char> buffer(LIBSSH2_BLOCK);
  for (uint64_t left = segment.size; left > 0;) {
    if (Synchronize::stopping())
      return false;
    local_file.read(
        buffer.data(),
        static_cast<std::streamsize>(std::min<uint64_t>(buffer.size(), left)));
    const auto read = static_cast<size_t>(local_file.gcount());
    if (read == 0 || !sftp_write_all(remote_file, buffer.data(), read))
      return false;
    left -= read;
    progress(read);
    transfer_limit::spend(read); // [TransferLimit.md#spend]
  }
  return true;
}

bool relay_segment(LIBSSH2_SFTP_HANDLE *src_file,
                   LIBSSH2_SFTP_HANDLE *dest_file, const Segment &segment,
                   const Progress &progress,
                   std::atomic<bool> &read_failed) // [SyncFileSsh.md#relay]
{
  libssh2_sftp_seek64(src_file, segment.offset);
  libssh2_sftp_seek64(dest_file, segment.offset);
  std::vector<char> buffer(LIBSSH2_BLOCK);
  for (uint64_t left = segment.size; left > 0;) {
    if (Synchronize::stopping())
      return false;
    const ssize_t read = libssh2_sftp_read(
        src_file, buffer.data(),
        static_cast<size_t>(std::min<uint64_t>(buffer.size(), left)));
    if (read <= 0) {
      read_failed = true;
      return false;
    }
    if (!sftp_write_all(dest_file, buffer.data(), static_cast<size_t>(read)))
      return false;
    left -= static_cast<uint64_t>(read);
    progress(static_cast<uint64_t>(read));
    transfer_limit::spend(
        static_cast<uint64_t>(read)); // [TransferLimit.md#spend]
  }
  return true;
}

class HelperSession { // [SyncFileSsh.md#helper-session-windows]
  SOCKET socket_ = INVALID_SOCKET;
  LIBSSH2_SESSION *session_ = nullptr;
  LIBSSH2_SFTP *sftp_ = nullptr;
  LIBSSH2_SFTP_HANDLE *file_ = nullptr;
  bool connect(const SshAccount &account)
  {
    ensure_libssh2_initialized();
    const HostConnection attempt = connect_host(
        account.host(), account.port()); // [HostConnect.md#connect_host]
    if (attempt.failure != ConnectFailure::None)
      return false;
    socket_ = attempt.socket;
    session_ = libssh2_session_init();
    if (session_ == nullptr)
      return false;
    apply_ssh_connect_timeout(session_);
    if (libssh2_session_handshake(session_, socket_) != 0 ||
        !verify_host_key(session_, account) ||
        !ssh_login::accepted(session_, account))
      return false;
    sftp_ = libssh2_sftp_init(session_);
    return sftp_ != nullptr;
  }

public:
  HelperSession() = default;
  ~HelperSession()
  {
    if (file_ != nullptr)
      libssh2_sftp_close(file_);
    if (sftp_ != nullptr)
      libssh2_sftp_shutdown(sftp_);
    if (session_ != nullptr) {
      libssh2_session_disconnect(session_, "Normal Shutdown");
      libssh2_session_free(session_);
    }
    if (socket_ != INVALID_SOCKET)
      closesocket(socket_);
  }
  HelperSession(const HelperSession &) = delete;
  HelperSession &operator=(const HelperSession &) = delete;
  LIBSSH2_SFTP_HANDLE *open(const wstring &place,
                            const std::string &remote_path, unsigned long flags)
  {
    const auto account = get_account_from_path(place);
    if (!account || !connect(*account))
      return nullptr;
    file_ = libssh2_sftp_open(sftp_, remote_path.c_str(), flags, 0);
    return file_;
  }
};

struct HelperStream { // [SyncFileSsh.md#helper-stream]
  LogContext context;
  HelperSession source, target;
  std::fstream local;
  explicit HelperStream(const LogContext::Text &text) : context(text) {}
};

std::function<Stream()> download_helper(const wstring &src,
                                        const std::string &remote_path,
                                        const wstring &part)
{
  return [src, remote_path, part, text = LogContext::of_thread()]() -> Stream {
    auto stream = std::make_unique<HelperStream>(text);
    LIBSSH2_SFTP_HANDLE *remote =
        stream->source.open(src, remote_path, LIBSSH2_FXF_READ);
    stream->local.open(std::filesystem::path(part),
                       std::ios::in | std::ios::out | std::ios::binary);
    if (remote == nullptr || !stream->local.is_open())
      return {};
    return [stream = std::move(stream), remote](const Segment &segment,
                                                const Progress &progress) {
      return download_segment(remote, stream->local, segment, progress);
    };
  };
}

std::function<Stream()> upload_helper(const wstring &src, const wstring &dest,
                                      const std::string &remote_path)
{
  return [src, dest, remote_path, text = LogContext::of_thread()]() -> Stream {
    auto stream = std::make_unique<HelperStream>(text);
    LIBSSH2_SFTP_HANDLE *remote =
        stream->target.open(dest, remote_path, LIBSSH2_FXF_WRITE);
    stream->local.open(std::filesystem::path(src),
                       std::ios::in | std::ios::binary);
    if (remote == nullptr || !stream->local.is_open())
      return {};
    return [stream = std::move(stream), remote](const Segment &segment,
                                                const Progress &progress) {
      return upload_segment(stream->local, remote, segment, progress);
    };
  };
}

std::function<Stream()> relay_helper(const wstring &src,
                                     const std::string &src_path,
                                     const wstring &dest,
                                     const std::string &dest_path,
                                     const Faults &faults)
{
  return [src, src_path, dest, dest_path, faults,
          text = LogContext::of_thread()]() -> Stream {
    auto stream = std::make_unique<HelperStream>(text);
    LIBSSH2_SFTP_HANDLE *from =
        stream->source.open(src, src_path, LIBSSH2_FXF_READ);
    LIBSSH2_SFTP_HANDLE *to =
        from != nullptr
            ? stream->target.open(dest, dest_path, LIBSSH2_FXF_WRITE)
            : nullptr;
    if (to == nullptr)
      return {};
    return [stream = std::move(stream), from, to,
            faults](const Segment &segment, const Progress &progress) {
      return relay_segment(from, to, segment, progress, faults->read_failed);
    };
  };
}

CopyResult segments_result(bool done, const char *failure)
{
  if (done)
    return CopyResult::OK;
  if (Synchronize::stopping())
    return CopyResult::Stopped;
  log_error(translation::translate(failure));
  return CopyResult::Error;
}

bool arrived(LIBSSH2_SFTP_HANDLE *remote_file, uint64_t size)
{
  LIBSSH2_SFTP_ATTRIBUTES written{};
  return libssh2_sftp_fstat(remote_file, &written) == 0 &&
         (written.flags & LIBSSH2_SFTP_ATTR_SIZE) != 0 &&
         written.filesize == size;
}

std::optional<uint64_t> size_of(LIBSSH2_SFTP_HANDLE *remote_file)
{
  LIBSSH2_SFTP_ATTRIBUTES whole{};
  if (libssh2_sftp_fstat(remote_file, &whole) != 0 ||
      (whole.flags & LIBSSH2_SFTP_ATTR_SIZE) == 0)
    return std::nullopt;
  return whole.filesize;
}

CopyResult
download_in_segments(Segmenting segmenting, const wstring &src,
                     const std::string &remote_path,
                     LIBSSH2_SFTP_HANDLE *remote_file, uint64_t size,
                     const wstring &dest) // [SyncFileSsh.md#segmented-download]
{
  PartFile part(dest, size);
  if (!part.open()) {
    log_error(translation::translate("local_file_open_error") + dest);
    return CopyResult::Error;
  }
  segmenting.helpers.open =
      download_helper(src, remote_path, part.path().wstring());
  const bool done = segments_done(
      size, segmenting, [&](const Segment &segment, const Progress &progress) {
        return download_segment(remote_file, part.file(), segment, progress);
      });
  return segments_result(done && part.publish(dest), "remote_file_read_error");
}

CopyResult
upload_in_segments(Segmenting segmenting, const wstring &src,
                   std::ifstream &local_file, const wstring &dest,
                   const std::string &remote_path,
                   LIBSSH2_SFTP_HANDLE *remote_file,
                   uint64_t size) // [SyncFileSsh.md#segmented-upload]
{
  segmenting.helpers.open = upload_helper(src, dest, remote_path);
  const bool done = segments_done(
      size, segmenting, [&](const Segment &segment, const Progress &progress) {
        return upload_segment(local_file, remote_file, segment, progress);
      });
  return segments_result(done && arrived(remote_file, size),
                         "remote_file_write_error");
}

CopyResult relay_in_segments(Segmenting segmenting, const wstring &src,
                             const std::string &src_path,
                             LIBSSH2_SFTP_HANDLE *src_file, const wstring &dest,
                             const std::string &dest_path,
                             LIBSSH2_SFTP_HANDLE *dest_file,
                             uint64_t size) // [SyncFileSsh.md#relay]
{
  const Faults faults = std::make_shared<StreamFaults>();
  segmenting.helpers.open =
      relay_helper(src, src_path, dest, dest_path, faults);
  const bool done = segments_done(
      size, segmenting, [&](const Segment &segment, const Progress &progress) {
        return relay_segment(src_file, dest_file, segment, progress,
                             faults->read_failed);
      });
  return segments_result(done && arrived(dest_file, size),
                         faults->read_failed ? "source_file_read_error"
                                             : "target_file_write_error");
}
} // namespace

CopyResult copy_ssh_to_fs(const wstring &src, const wstring &dest)
{
  log_debug(L"copy_ssh_to_fs: " + src + L" -> " + dest);

  auto account_opt = get_account_from_path(src);
  if (!account_opt.has_value()) {
    log_error(translation::translate("ssh_account_not_found_for") + src);
    return CopyResult::Error;
  }
  const SshAccount &account = account_opt.value();
  std::string remote_path = get_remote_path(src);

  ensure_libssh2_initialized();
  const HostConnection attempt = connect_host(
      account.host(), account.port()); // [HostConnect.md#connect_host]
  SOCKET sock = attempt.socket;
  if (attempt.failure == ConnectFailure::Resolve) {
    log_warning(
        translation::translate("host_name_not_resolvable") +
        string_to_wstring(
            account.host())); // [SyncFileSsh.md#unreachable-is-a-warning]
    return CopyResult::Error;
  }
  if (attempt.failure == ConnectFailure::Connect) {
    log_warning(
        translation::translate("ssh_connect_error_for_host") +
        string_to_wstring(
            account.host())); // [SyncFileSsh.md#unreachable-is-a-warning]
    return CopyResult::Error;
  }

  LIBSSH2_SESSION *session = libssh2_session_init();
  if (!session) {
    log_error(translation::translate("ssh_session_create_error"));
    closesocket(sock);
    return CopyResult::Error;
  }
  apply_ssh_connect_timeout(session);

  if (libssh2_session_handshake(session, sock) != 0) {
    log_error(translation::translate("ssh_handshake_failed"));
    libssh2_session_free(session);
    closesocket(sock);
    return CopyResult::Error;
  }

  if (!verify_host_key(session, account)) {
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return CopyResult::Error;
  }

  if (!ssh_login::accepted(session, account)) {
    log_error(translation::translate("ssh_auth_failed"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return CopyResult::Error;
  }

  LIBSSH2_SFTP *sftp_session = libssh2_sftp_init(session);
  if (!sftp_session) {
    log_error(translation::translate("sftp_session_create_error"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return CopyResult::Error;
  }

  LIBSSH2_SFTP_HANDLE *remote_file =
      libssh2_sftp_open(sftp_session, remote_path.c_str(), LIBSSH2_FXF_READ, 0);
  if (!remote_file) {
    log_error(translation::translate("remote_file_open_error") +
              string_to_wstring(remote_path));
    libssh2_sftp_shutdown(sftp_session);
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return CopyResult::Error;
  }

  std::ofstream local_file(
      std::filesystem::path(dest),
      std::ios::binary); // [SyncFileSsh.md#wide-file-names]
  if (!local_file.is_open()) {
    log_error(translation::translate("local_file_open_error") + dest);
    libssh2_sftp_close(remote_file);
    libssh2_sftp_shutdown(sftp_session);
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return CopyResult::Error;
  }

  std::vector<char> buffer(65536);
  ssize_t bytes_read = 0;
  uint64_t copied = 0;
  CopyResult result = CopyResult::OK;
  const Segmenting segmenting = segmenting_for(src);
  const std::optional<uint64_t> size = size_of(remote_file);
  const bool in_pieces =
      size && segmenting.wanted(*size); // [SyncFileSsh.md#segments-windows]
  if (in_pieces) {
    local_file.close();
    result = download_in_segments(segmenting, src, remote_path, remote_file,
                                  *size, dest);
  }

  while (!in_pieces && (bytes_read = libssh2_sftp_read(
                            remote_file, buffer.data(), buffer.size())) > 0) {
    if (Synchronize::stopping()) {
      log_debug(L"Stopped");
      result = CopyResult::Stopped;
      break;
    }
    local_file.write(buffer.data(), bytes_read);
    if (!local_file.good()) {
      log_error(translation::translate("local_file_write_error"));
      result = CopyResult::Error;
      break;
    }
    report_transferred(copied += static_cast<uint64_t>(bytes_read));
  }

  if (bytes_read < 0) {
    log_error(translation::translate("remote_file_read_error"));
    result = CopyResult::Error;
  }

  LIBSSH2_SFTP_ATTRIBUTES attributes{};
  const bool attributes_read =
      libssh2_sftp_fstat(remote_file, &attributes) == 0;

  local_file.close();
  if (result == CopyResult::OK &&
      attributes_read) // [SyncFileSsh.md#transfer-keeps-the-modification-time]
    keep_local_time(dest, static_cast<std::time_t>(attributes.mtime));
  libssh2_sftp_close(remote_file);
  libssh2_sftp_shutdown(sftp_session);
  libssh2_session_disconnect(session, "Normal Shutdown");
  libssh2_session_free(session);
  closesocket(sock);

  return result;
}

CopyResult copy_ssh_to_ssh(const wstring &src, const wstring &dest)
{
  log_debug(L"copy_ssh_to_ssh: " + src + L" -> " + dest);
  target_kept = false; // [SyncFileSsh.md#target-kept]

  auto src_account_opt = get_account_from_path(src);
  if (!src_account_opt.has_value()) {
    log_error(translation::translate("ssh_account_not_found_source") + src);
    return CopyResult::Error;
  }
  const SshAccount &src_account = src_account_opt.value();
  std::string src_remote_path = get_remote_path(src);

  auto dest_account_opt = get_account_from_path(dest);
  if (!dest_account_opt.has_value()) {
    log_error(translation::translate("ssh_account_not_found_target") + dest);
    return CopyResult::Error;
  }
  const SshAccount &dest_account = dest_account_opt.value();
  std::string dest_remote_path = get_remote_path(dest);

  ensure_libssh2_initialized();
  const HostConnection src_attempt = connect_host(
      src_account.host(), src_account.port()); // [HostConnect.md#connect_host]
  SOCKET src_sock = src_attempt.socket;
  if (src_attempt.failure == ConnectFailure::Resolve) {
    log_warning(
        translation::translate("source_host_name_resolve_error") +
        string_to_wstring(
            src_account.host())); // [SyncFileSsh.md#unreachable-is-a-warning]
    return CopyResult::Error;
  }
  if (src_attempt.failure == ConnectFailure::Connect) {
    log_warning(translation::translate(
        "ssh_connect_error_source")); // [SyncFileSsh.md#unreachable-is-a-warning]
    return CopyResult::Error;
  }

  LIBSSH2_SESSION *src_session = libssh2_session_init();
  if (!src_session) {
    log_error(translation::translate("source_ssh_session_create_error"));
    closesocket(src_sock);
    return CopyResult::Error;
  }
  apply_ssh_connect_timeout(src_session);

  if (libssh2_session_handshake(src_session, src_sock) != 0) {
    log_error(translation::translate("ssh_handshake_error_source"));
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }

  if (!verify_host_key(src_session, src_account)) {
    libssh2_session_disconnect(src_session, "Normal Shutdown");
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }

  if (!ssh_login::accepted(src_session, src_account)) {
    log_error(translation::translate("ssh_auth_error_source"));
    libssh2_session_disconnect(src_session, "Normal Shutdown");
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }

  LIBSSH2_SFTP *src_sftp_session = libssh2_sftp_init(src_session);
  if (!src_sftp_session) {
    log_error(translation::translate("source_sftp_session_create_error"));
    libssh2_session_disconnect(src_session, "Normal Shutdown");
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }

  const HostConnection dest_attempt =
      connect_host(dest_account.host(),
                   dest_account.port()); // [HostConnect.md#connect_host]
  SOCKET dest_sock = dest_attempt.socket;
  if (dest_attempt.failure == ConnectFailure::Resolve) {
    log_warning(
        translation::translate("target_host_name_resolve_error") +
        string_to_wstring(
            dest_account.host())); // [SyncFileSsh.md#unreachable-is-a-warning]
    libssh2_sftp_shutdown(src_sftp_session);
    libssh2_session_disconnect(src_session, "Normal Shutdown");
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }
  if (dest_attempt.failure == ConnectFailure::Connect) {
    log_warning(translation::translate(
        "ssh_connect_error_target")); // [SyncFileSsh.md#unreachable-is-a-warning]
    libssh2_sftp_shutdown(src_sftp_session);
    libssh2_session_disconnect(src_session, "Normal Shutdown");
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }

  LIBSSH2_SESSION *dest_session = libssh2_session_init();
  if (!dest_session) {
    log_error(translation::translate("target_ssh_session_create_error"));
    closesocket(dest_sock);
    libssh2_sftp_shutdown(src_sftp_session);
    libssh2_session_disconnect(src_session, "Normal Shutdown");
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }
  apply_ssh_connect_timeout(dest_session);

  if (libssh2_session_handshake(dest_session, dest_sock) != 0) {
    log_error(translation::translate("ssh_handshake_error_target"));
    libssh2_session_free(dest_session);
    closesocket(dest_sock);
    libssh2_sftp_shutdown(src_sftp_session);
    libssh2_session_disconnect(src_session, "Normal Shutdown");
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }

  if (!verify_host_key(dest_session, dest_account)) {
    libssh2_session_disconnect(dest_session, "Normal Shutdown");
    libssh2_session_free(dest_session);
    closesocket(dest_sock);
    libssh2_sftp_shutdown(src_sftp_session);
    libssh2_session_disconnect(src_session, "Normal Shutdown");
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }

  if (!ssh_login::accepted(dest_session, dest_account)) {
    log_error(translation::translate("ssh_auth_error_target"));
    libssh2_session_disconnect(dest_session, "Normal Shutdown");
    libssh2_session_free(dest_session);
    closesocket(dest_sock);
    libssh2_sftp_shutdown(src_sftp_session);
    libssh2_session_disconnect(src_session, "Normal Shutdown");
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }

  LIBSSH2_SFTP *dest_sftp_session = libssh2_sftp_init(dest_session);
  if (!dest_sftp_session) {
    log_error(translation::translate("target_sftp_session_create_error"));
    libssh2_session_disconnect(dest_session, "Normal Shutdown");
    libssh2_session_free(dest_session);
    closesocket(dest_sock);
    libssh2_sftp_shutdown(src_sftp_session);
    libssh2_session_disconnect(src_session, "Normal Shutdown");
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }

  LIBSSH2_SFTP_HANDLE *src_file = libssh2_sftp_open(
      src_sftp_session, src_remote_path.c_str(), LIBSSH2_FXF_READ, 0);
  if (!src_file) {
    log_error(translation::translate("source_file_open_error") +
              string_to_wstring(src_remote_path));
    libssh2_sftp_shutdown(dest_sftp_session);
    libssh2_session_disconnect(dest_session, "Normal Shutdown");
    libssh2_session_free(dest_session);
    closesocket(dest_sock);
    libssh2_sftp_shutdown(src_sftp_session);
    libssh2_session_disconnect(src_session, "Normal Shutdown");
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }

  LIBSSH2_SFTP_HANDLE *dest_file =
      open_for_write(dest_session, dest_sftp_session, dest_remote_path,
                     LIBSSH2_SFTP_S_IRUSR | LIBSSH2_SFTP_S_IWUSR |
                         LIBSSH2_SFTP_S_IRGRP | LIBSSH2_SFTP_S_IROTH);
  if (!dest_file) {
    log_error(translation::translate("target_file_open_error") +
              string_to_wstring(dest_remote_path));
    libssh2_sftp_close(src_file);
    libssh2_sftp_shutdown(dest_sftp_session);
    libssh2_session_disconnect(dest_session, "Normal Shutdown");
    libssh2_session_free(dest_session);
    closesocket(dest_sock);
    libssh2_sftp_shutdown(src_sftp_session);
    libssh2_session_disconnect(src_session, "Normal Shutdown");
    libssh2_session_free(src_session);
    closesocket(src_sock);
    return CopyResult::Error;
  }

  std::vector<char> buffer(65536);
  ssize_t bytes_read = 0;
  uint64_t copied = 0;
  CopyResult result = CopyResult::OK;
  const Segmenting segmenting = segmenting_between(src, dest);
  const std::optional<uint64_t> size = size_of(src_file);
  const bool in_pieces =
      size && segmenting.wanted(*size); // [SyncFileSsh.md#segments-windows]
  if (in_pieces)
    result = relay_in_segments(segmenting, src, src_remote_path, src_file, dest,
                               dest_remote_path, dest_file, *size);

  while (!in_pieces && (bytes_read = libssh2_sftp_read(src_file, buffer.data(),
                                                       buffer.size())) > 0) {
    if (Synchronize::stopping()) {
      log_debug(L"Stopped");
      result = CopyResult::Stopped;
      break;
    }
    if (!sftp_write_all(dest_file, buffer.data(),
                        static_cast<size_t>(bytes_read))) {
      log_error(translation::translate("target_file_write_error"));
      result = CopyResult::Error;
      break;
    }
    report_transferred(copied += static_cast<uint64_t>(bytes_read));
  }

  if (bytes_read < 0) {
    log_error(translation::translate("source_file_read_error"));
    result = CopyResult::Error;
  }

  LIBSSH2_SFTP_ATTRIBUTES attributes{};
  const bool attributes_read = libssh2_sftp_fstat(src_file, &attributes) == 0;

  libssh2_sftp_close(dest_file);
  if (result == CopyResult::OK &&
      attributes_read) // [SyncFileSsh.md#transfer-keeps-the-modification-time]
    report_unkept(dest,
                  keep_remote_time(dest_sftp_session, dest_remote_path,
                                   static_cast<std::time_t>(attributes.mtime)),
                  true);
  libssh2_sftp_close(src_file);
  libssh2_sftp_shutdown(dest_sftp_session);
  libssh2_session_disconnect(dest_session, "Normal Shutdown");
  libssh2_session_free(dest_session);
  closesocket(dest_sock);
  libssh2_sftp_shutdown(src_sftp_session);
  libssh2_session_disconnect(src_session, "Normal Shutdown");
  libssh2_session_free(src_session);
  closesocket(src_sock);

  return result;
}

CopyResult copy_fs_to_ssh(const wstring &src, const wstring &dest)
{
  log_debug(L"copy_fs_to_ssh: " + src + L" -> " + dest);
  target_kept = false; // [SyncFileSsh.md#target-kept]

  auto account_opt = get_account_from_path(dest);
  if (!account_opt.has_value()) {
    log_error(translation::translate("ssh_account_not_found_for") + dest);
    return CopyResult::Error;
  }
  const SshAccount &account = account_opt.value();
  std::string remote_path = get_remote_path(dest);

  std::ifstream local_file(
      std::filesystem::path(src),
      std::ios::binary); // [SyncFileSsh.md#wide-file-names]
  if (!local_file.is_open()) {
    log_error(translation::translate("local_file_open_error") + src);
    return CopyResult::Error;
  }

  ensure_libssh2_initialized();
  const HostConnection attempt = connect_host(
      account.host(), account.port()); // [HostConnect.md#connect_host]
  SOCKET sock = attempt.socket;
  if (attempt.failure == ConnectFailure::Resolve) {
    log_warning(
        translation::translate("host_name_not_resolvable") +
        string_to_wstring(
            account.host())); // [SyncFileSsh.md#unreachable-is-a-warning]
    return CopyResult::Error;
  }
  if (attempt.failure == ConnectFailure::Connect) {
    log_warning(translation::translate(
        "server_connect_failed")); // [SyncFileSsh.md#unreachable-is-a-warning]
    return CopyResult::Error;
  }

  LIBSSH2_SESSION *session = libssh2_session_init();
  if (!session) {
    log_error(translation::translate("ssh_session_create_error"));
    closesocket(sock);
    return CopyResult::Error;
  }
  apply_ssh_connect_timeout(session);

  if (libssh2_session_handshake(session, sock) != 0) {
    log_error(translation::translate("ssh_handshake_failed"));
    libssh2_session_free(session);
    closesocket(sock);
    return CopyResult::Error;
  }

  if (!verify_host_key(session, account)) {
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return CopyResult::Error;
  }

  if (!ssh_login::accepted(session, account)) {
    log_error(translation::translate("ssh_auth_failed"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return CopyResult::Error;
  }

  LIBSSH2_SFTP *sftp_session = libssh2_sftp_init(session);
  if (!sftp_session) {
    log_error(translation::translate("sftp_session_create_error"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return CopyResult::Error;
  }

  LIBSSH2_SFTP_HANDLE *remote_file =
      open_for_write(session, sftp_session, remote_path,
                     LIBSSH2_SFTP_S_IRUSR | LIBSSH2_SFTP_S_IWUSR);
  if (!remote_file) {
    log_error(translation::translate("remote_file_open_write_error") +
              string_to_wstring(remote_path));
    libssh2_sftp_shutdown(sftp_session);
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return CopyResult::Error;
  }
  std::vector<char> buffer(65536);
  uint64_t copied = 0;
  CopyResult result = CopyResult::OK;
  const Segmenting segmenting = segmenting_for(dest);
  const uint64_t size = local_size_of(src);
  const bool in_pieces =
      segmenting.wanted(size); // [SyncFileSsh.md#segments-windows]
  if (in_pieces)
    result = upload_in_segments(segmenting, src, local_file, dest, remote_path,
                                remote_file, size);

  while (!in_pieces && (local_file.read(buffer.data(), buffer.size()) ||
                        local_file.gcount() > 0)) {
    if (Synchronize::stopping()) {
      log_debug(L"Stopped");
      result = CopyResult::Stopped;
      break;
    }
    std::streamsize bytes_read = local_file.gcount();
    if (!sftp_write_all(remote_file, buffer.data(),
                        static_cast<size_t>(bytes_read))) {
      log_error(translation::translate("remote_file_write_error"));
      result = CopyResult::Error;
      break;
    }
    report_transferred(copied += static_cast<uint64_t>(bytes_read));
  }

  if (result == CopyResult::OK && local_file.bad()) {
    log_error(translation::translate("local_file_read_error"));
    result = CopyResult::Error;
  }

  local_file.close();
  libssh2_sftp_close(remote_file);
  if (result ==
      CopyResult::OK) // [SyncFileSsh.md#transfer-keeps-the-modification-time]
    report_unkept(
        dest, keep_remote_time(sftp_session, remote_path, local_time_of(src)),
        true);
  libssh2_sftp_shutdown(sftp_session);
  libssh2_session_disconnect(session, "Normal Shutdown");
  libssh2_session_free(session);
  closesocket(sock);

  return result;
}

bool ssh_exists(const std::wstring &path)
{
  log_debug(L"ssh_exists: " + path);

  auto account_opt = get_account_from_path(path);
  if (!account_opt.has_value()) {
    log_error(translation::translate("ssh_account_not_found_for") + path);
    return false;
  }
  const SshAccount &account = account_opt.value();
  std::string remote_path = get_remote_path(path);

  ensure_libssh2_initialized();
  const HostConnection attempt = connect_host(
      account.host(), account.port()); // [HostConnect.md#connect_host]
  SOCKET sock = attempt.socket;
  if (attempt.failure == ConnectFailure::Resolve) {
    log_warning(
        translation::translate("host_name_not_resolvable") +
        string_to_wstring(
            account.host())); // [SyncFileSsh.md#unreachable-is-a-warning]
    return false;
  }
  if (attempt.failure == ConnectFailure::Connect) {
    log_warning(translation::translate(
        "server_connect_failed")); // [SyncFileSsh.md#unreachable-is-a-warning]
    return false;
  }

  LIBSSH2_SESSION *session = libssh2_session_init();
  if (!session) {
    log_error(translation::translate("ssh_session_create_error"));
    closesocket(sock);
    return false;
  }
  apply_ssh_connect_timeout(session);

  if (libssh2_session_handshake(session, sock) != 0) {
    log_error(translation::translate("ssh_handshake_failed"));
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  if (!verify_host_key(session, account)) {
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  if (!ssh_login::accepted(session, account)) {
    log_error(translation::translate("ssh_auth_failed"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  LIBSSH2_SFTP *sftp_session = libssh2_sftp_init(session);
  if (!sftp_session) {
    log_error(translation::translate("sftp_session_create_error"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  LIBSSH2_SFTP_ATTRIBUTES attrs;
  int rc = libssh2_sftp_stat(sftp_session, remote_path.c_str(), &attrs);
  bool exists = (rc == 0);

  libssh2_sftp_shutdown(sftp_session);
  libssh2_session_disconnect(session, "Normal Shutdown");
  libssh2_session_free(session);
  closesocket(sock);

  return exists;
}

bool ssh_is_directory(const std::wstring &path)
{
  log_debug(L"ssh_is_directory: " + path);
#ifdef _TEST
  ++ssh_is_directory_call_count;
#endif

  auto account_opt = get_account_from_path(path);
  if (!account_opt.has_value()) {
    log_error(translation::translate("ssh_account_not_found_for") + path);
    return false;
  }
  const SshAccount &account = account_opt.value();
  std::string remote_path = get_remote_path(path);

  ensure_libssh2_initialized();
  const HostConnection attempt = connect_host(
      account.host(), account.port()); // [HostConnect.md#connect_host]
  SOCKET sock = attempt.socket;
  if (attempt.failure == ConnectFailure::Resolve) {
    log_warning(
        translation::translate("host_name_not_resolvable") +
        string_to_wstring(
            account.host())); // [SyncFileSsh.md#unreachable-is-a-warning]
    return false;
  }
  if (attempt.failure == ConnectFailure::Connect) {
    log_warning(translation::translate(
        "server_connect_failed")); // [SyncFileSsh.md#unreachable-is-a-warning]
    return false;
  }

  LIBSSH2_SESSION *session = libssh2_session_init();
  if (!session) {
    log_error(translation::translate("ssh_session_create_error"));
    closesocket(sock);
    return false;
  }
  apply_ssh_connect_timeout(session);

  if (libssh2_session_handshake(session, sock) != 0) {
    log_error(translation::translate("ssh_handshake_failed"));
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  if (!verify_host_key(session, account)) {
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  if (!ssh_login::accepted(session, account)) {
    log_error(translation::translate("ssh_auth_failed"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  LIBSSH2_SFTP *sftp_session = libssh2_sftp_init(session);
  if (!sftp_session) {
    log_error(translation::translate("sftp_session_create_error"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  LIBSSH2_SFTP_ATTRIBUTES attrs;
  int rc = libssh2_sftp_stat(sftp_session, remote_path.c_str(), &attrs);
  bool is_dir = rc == 0 && LIBSSH2_SFTP_S_ISDIR(attrs.permissions);

  libssh2_sftp_shutdown(sftp_session);
  libssh2_session_disconnect(session, "Normal Shutdown");
  libssh2_session_free(session);
  closesocket(sock);

  return is_dir;
}

bool ssh_mkdir(const std::wstring &path)
{
  log_debug(L"ssh_mkdir: " + path);
  auto account_opt = get_account_from_path(path);
  if (!account_opt.has_value()) {
    log_error(translation::translate("ssh_account_not_found_for") + path);
    return false;
  }
  const SshAccount &account = account_opt.value();
  std::string remote_path = win_to_sftp_path(get_remote_path(path));

  ensure_libssh2_initialized();
  const HostConnection attempt = connect_host(
      account.host(), account.port()); // [HostConnect.md#connect_host]
  SOCKET sock = attempt.socket;
  if (attempt.failure == ConnectFailure::Resolve) {
    log_warning(
        translation::translate("host_name_not_resolvable") +
        string_to_wstring(
            account.host())); // [SyncFileSsh.md#unreachable-is-a-warning]
    return false;
  }
  if (attempt.failure == ConnectFailure::Connect) {
    log_warning(translation::translate(
        "server_connect_failed")); // [SyncFileSsh.md#unreachable-is-a-warning]
    return false;
  }

  LIBSSH2_SESSION *session = libssh2_session_init();
  if (!session) {
    log_error(translation::translate("ssh_session_create_error"));
    closesocket(sock);
    return false;
  }
  apply_ssh_connect_timeout(session);

  if (libssh2_session_handshake(session, sock) != 0) {
    log_error(translation::translate("ssh_handshake_failed"));
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  if (!verify_host_key(session, account)) {
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  if (!ssh_login::accepted(session, account)) {
    log_error(translation::translate("ssh_auth_failed"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  LIBSSH2_SFTP *sftp_session = libssh2_sftp_init(session);
  if (!sftp_session) {
    log_error(translation::translate("sftp_session_create_error"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  int rc = libssh2_sftp_mkdir(sftp_session, remote_path.c_str(),
                              LIBSSH2_SFTP_S_IRWXU | LIBSSH2_SFTP_S_IRGRP |
                                  LIBSSH2_SFTP_S_IXGRP | LIBSSH2_SFTP_S_IROTH |
                                  LIBSSH2_SFTP_S_IXOTH);
  bool success = (rc == 0);
  if (!success)
    log_error(translation::translate("remote_dir_create_error") +
              string_to_wstring(remote_path));

  libssh2_sftp_shutdown(sftp_session);
  libssh2_session_disconnect(session, "Normal Shutdown");
  libssh2_session_free(session);
  closesocket(sock);

  return success;
}

static bool ssh_sftp_call(
    const std::wstring &path,
    const std::function<int(LIBSSH2_SFTP *, const std::string &)> &call,
    const char *error_msgid,
    bool *unreachable = nullptr) // [SyncFileSsh.md#ssh_rmdir]
{
  auto account_opt = get_account_from_path(path);
  if (!account_opt.has_value()) {
    log_error(translation::translate("ssh_account_not_found_for") + path);
    return false;
  }
  const SshAccount &account = account_opt.value();
  std::string remote_path = win_to_sftp_path(get_remote_path(path));

  ensure_libssh2_initialized();
  const HostConnection attempt = connect_host(
      account.host(), account.port()); // [HostConnect.md#connect_host]
  SOCKET sock = attempt.socket;
  if (attempt.failure != ConnectFailure::None && unreachable != nullptr)
    *unreachable = true;
  if (attempt.failure == ConnectFailure::Resolve) {
    log_warning(
        translation::translate("host_name_not_resolvable") +
        string_to_wstring(
            account.host())); // [SyncFileSsh.md#unreachable-is-a-warning]
    return false;
  }
  if (attempt.failure == ConnectFailure::Connect) {
    log_warning(translation::translate(
        "server_connect_failed")); // [SyncFileSsh.md#unreachable-is-a-warning]
    return false;
  }

  LIBSSH2_SESSION *session = libssh2_session_init();
  if (!session) {
    log_error(translation::translate("ssh_session_create_error"));
    closesocket(sock);
    return false;
  }
  apply_ssh_connect_timeout(session);

  if (libssh2_session_handshake(session, sock) != 0) {
    log_error(translation::translate("ssh_handshake_failed"));
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  if (!verify_host_key(session, account)) {
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  if (!ssh_login::accepted(session, account)) {
    log_error(translation::translate("ssh_auth_failed"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  LIBSSH2_SFTP *sftp_session = libssh2_sftp_init(session);
  if (!sftp_session) {
    log_error(translation::translate("sftp_session_create_error"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return false;
  }

  const bool success = call(sftp_session, remote_path) == 0;
  if (!success)
    log_error(translation::translate(error_msgid) +
              string_to_wstring(remote_path));

  libssh2_sftp_shutdown(sftp_session);
  libssh2_session_disconnect(session, "Normal Shutdown");
  libssh2_session_free(session);
  closesocket(sock);

  return success;
}

static bool remote_read_only(
    LIBSSH2_SFTP *sftp,
    std::string remote_path) // [SyncFileSsh.md#ssh_read_only_filesystem]
{
  for (;;) {
    LIBSSH2_SFTP_STATVFS volume{};
    if (libssh2_sftp_statvfs(sftp, remote_path.c_str(), remote_path.size(),
                             &volume) == 0)
      return (volume.f_flag & LIBSSH2_SFTP_ST_RDONLY) != 0;
    const std::size_t slash = remote_path.find_last_of('/');
    if (libssh2_sftp_last_error(sftp) != LIBSSH2_FX_NO_SUCH_FILE ||
        slash == std::string::npos || remote_path.size() <= 1)
      return false;
    remote_path = slash == 0 ? "/" : remote_path.substr(0, slash);
  }
}

bool ssh_read_only_filesystem(
    const std::wstring &path) // [SyncFileSsh.md#ssh_read_only_filesystem]
{
  bool read_only = false;
  ssh_sftp_call(
      path,
      [&](LIBSSH2_SFTP *sftp, const std::string &remote) {
        read_only = remote_read_only(sftp, remote);
        return 0;
      },
      "remote_file_delete_error");
  return read_only;
}

std::optional<uint64_t>
ssh_room_for(const std::wstring &file,
             bool old_file_stays) // [SyncFileSsh.md#ssh_room_for]
{
  std::optional<uint64_t> room;
  ssh_sftp_call(
      file,
      [&](LIBSSH2_SFTP *sftp, const std::string &remote) {
        const std::string directory = remote.substr(
            0, std::max<std::size_t>(remote.find_last_of('/'), 1));
        LIBSSH2_SFTP_STATVFS volume{};
        if (libssh2_sftp_statvfs(sftp, directory.c_str(), directory.size(),
                                 &volume) != 0 ||
            volume.f_blocks == 0)
          return 0;
        LIBSSH2_SFTP_ATTRIBUTES old_file{};
        const bool replaced =
            !old_file_stays &&
            libssh2_sftp_stat(sftp, remote.c_str(), &old_file) == 0 &&
            (old_file.flags & LIBSSH2_SFTP_ATTR_SIZE) != 0;
        room = static_cast<uint64_t>(volume.f_bavail) * volume.f_frsize +
               (replaced ? old_file.filesize : 0);
        return 0;
      },
      "remote_file_delete_error");
  return room;
}

static fsu::FileInfoResult removal_refusal(
    const std::wstring &path,
    const std::function<int(LIBSSH2_SFTP *, const std::string &)> &remove,
    const char *error_msgid) // [SyncFileSsh.md#removal-refusal]
{
  fsu::FileInfoResult refusal = fsu::FileInfoResult::ErrorWriteFileInfo;
  bool unreachable = false;
  ssh_sftp_call(
      path,
      [&](LIBSSH2_SFTP *sftp, const std::string &remote) {
        const int failure = remove(sftp, remote);
        const unsigned long reason =
            failure == 0 ? LIBSSH2_FX_OK : libssh2_sftp_last_error(sftp);
        if (failure == 0)
          refusal = fsu::FileInfoResult::OK;
        else if (reason == LIBSSH2_FX_NO_SUCH_FILE)
          refusal = fsu::FileInfoResult::FileNotExist;
        else if (reason == LIBSSH2_FX_PERMISSION_DENIED)
          refusal = fsu::FileInfoResult::PermissionDenied;
        else if (reason == LIBSSH2_FX_WRITE_PROTECT ||
                 remote_read_only(
                     sftp, remote)) // [SyncFileSsh.md#ssh_read_only_filesystem]
          refusal = fsu::FileInfoResult::ReadOnlyFilesystem;
        return refusal == fsu::FileInfoResult::FileNotExist ? 0 : failure;
      },
      error_msgid, &unreachable);
  return unreachable ? fsu::FileInfoResult::ServerUnreachable : refusal;
}

fsu::FileInfoResult
ssh_remove_refusal(const std::wstring &path) // [SyncFileSsh.md#removal-refusal]
{
  log_debug(L"ssh_remove_file: " + path);
  return removal_refusal(
      path,
      [](LIBSSH2_SFTP *sftp, const std::string &remote) {
        return libssh2_sftp_unlink(sftp, remote.c_str());
      },
      "remote_file_delete_error");
}

fsu::FileInfoResult
ssh_rmdir_refusal(const std::wstring &path) // [SyncFileSsh.md#ssh_rmdir]
{
  log_debug(L"ssh_rmdir: " + path);
  return removal_refusal(
      path,
      [](LIBSSH2_SFTP *sftp, const std::string &remote) {
        return libssh2_sftp_rmdir(sftp, remote.c_str());
      },
      "remote_dir_delete_error");
}

bool ssh_rename(const std::wstring &from,
                const std::wstring &to) // [SyncFileSsh.md#ssh_rename]
{
  log_debug(L"ssh_rename: " + from + L" -> " + to);
  const std::string remote_to = win_to_sftp_path(get_remote_path(to));
  return ssh_sftp_call(
      from,
      [&](LIBSSH2_SFTP *sftp, const std::string &remote) {
        return libssh2_sftp_rename(sftp, remote.c_str(), remote_to.c_str());
      },
      "remote_rename_error");
}

std::vector<SshDirEntry> ssh_list_dir(const std::wstring &path)
{
  log_debug(L"ssh_list_dir: " + path);
  std::vector<SshDirEntry> entries;

  auto account_opt = get_account_from_path(path);
  if (!account_opt.has_value()) {
    log_error(translation::translate("ssh_account_not_found_for") + path);
    return entries;
  }
  const SshAccount &account = account_opt.value();
  std::string remote_path = get_remote_path(path);

  ensure_libssh2_initialized();
  const HostConnection attempt = connect_host(
      account.host(), account.port()); // [HostConnect.md#connect_host]
  SOCKET sock = attempt.socket;
  if (attempt.failure == ConnectFailure::Resolve) {
    log_warning(
        translation::translate("host_name_not_resolvable") +
        string_to_wstring(
            account.host())); // [SyncFileSsh.md#unreachable-is-a-warning]
    return entries;
  }
  if (attempt.failure == ConnectFailure::Connect) {
    log_warning(translation::translate(
        "server_connect_failed")); // [SyncFileSsh.md#unreachable-is-a-warning]
    return entries;
  }

  LIBSSH2_SESSION *session = libssh2_session_init();
  if (!session) {
    log_error(translation::translate("ssh_session_create_error"));
    closesocket(sock);
    return entries;
  }
  apply_ssh_connect_timeout(session);

  if (libssh2_session_handshake(session, sock) != 0) {
    log_error(translation::translate("ssh_handshake_failed"));
    libssh2_session_free(session);
    closesocket(sock);
    return entries;
  }

  if (!verify_host_key(session, account)) {
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return entries;
  }

  if (!ssh_login::accepted(session, account)) {
    log_error(translation::translate("ssh_auth_failed"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return entries;
  }

  LIBSSH2_SFTP *sftp_session = libssh2_sftp_init(session);
  if (!sftp_session) {
    log_error(translation::translate("sftp_session_create_error"));
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return entries;
  }

  LIBSSH2_SFTP_HANDLE *dir =
      libssh2_sftp_opendir(sftp_session, remote_path.c_str());
  if (!dir) {
    log_error(translation::translate("remote_dir_open_error") +
              string_to_wstring(remote_path));
    libssh2_sftp_shutdown(sftp_session);
    libssh2_session_disconnect(session, "Normal Shutdown");
    libssh2_session_free(session);
    closesocket(sock);
    return entries;
  }

  char buffer[512];
  LIBSSH2_SFTP_ATTRIBUTES attrs;
  int rc = 0;
  while ((rc = libssh2_sftp_readdir(dir, buffer, sizeof(buffer), &attrs)) > 0) {
    std::string name = buffer;
    if (listed(name, remote_path)) {
      SshDirEntry entry;
      entry.name = string_to_wstring(name);
      entry.is_directory = LIBSSH2_SFTP_S_ISDIR(attrs.permissions);
      entry.is_regular_file = LIBSSH2_SFTP_S_ISREG(attrs.permissions);
      entry.is_symlink = LIBSSH2_SFTP_S_ISLNK(attrs.permissions);
      entry.size = attrs.filesize;
      entries.push_back(entry);
    }
  }
  if (rc <
      0) // 0 is EOF, negative is an error mid-listing - see the UNIX variant above
    log_error(translation::translate("remote_dir_read_incomplete") +
              string_to_wstring(remote_path));

  libssh2_sftp_closedir(dir);
  libssh2_sftp_shutdown(sftp_session);
  libssh2_session_disconnect(session, "Normal Shutdown");
  libssh2_session_free(session);
  closesocket(sock);

  return entries;
}

static SshLink
link_of(LIBSSH2_SFTP *sftp, const std::string &remote,
        const LIBSSH2_SFTP_ATTRIBUTES &entry) // [SyncFileSsh.md#links]
{
  if (!LIBSSH2_SFTP_S_ISLNK(entry.permissions))
    return {true,  false, LIBSSH2_SFTP_S_ISDIR(entry.permissions) != 0,
            false, {},    true};
  char text[4096];
  const int length =
      libssh2_sftp_readlink(sftp, remote.c_str(), text, sizeof(text));
  LIBSSH2_SFTP_ATTRIBUTES target;
  const bool resolves = libssh2_sftp_stat(sftp, remote.c_str(), &target) == 0;
  return {true,
          true,
          false,
          resolves && LIBSSH2_SFTP_S_ISDIR(target.permissions) != 0,
          string_to_wstring(std::string(
              text, length > 0 ? static_cast<std::size_t>(length) : 0)),
          resolves};
}

std::optional<std::wstring>
ssh_real_path(const std::wstring &path) // [SyncFileSsh.md#real-path]
{
  std::optional<std::wstring> answer;
  ssh_sftp_call(
      path,
      [&](LIBSSH2_SFTP *sftp, const std::string &remote) {
        char resolved[4096];
        LIBSSH2_SFTP_ATTRIBUTES entry;
        const int length =
            libssh2_sftp_stat(sftp, remote.c_str(), &entry) == 0
                ? libssh2_sftp_realpath(sftp, remote.c_str(), resolved,
                                        sizeof(resolved))
                : -1;
        if (length > 0)
          answer = string_to_wstring(
              std::string(resolved, static_cast<std::size_t>(length)));
        return 0;
      },
      "remote_dir_open_error");
  return answer;
}

std::optional<SshLink>
ssh_link_info(const std::wstring &path) // [SyncFileSsh.md#links]
{
  std::optional<SshLink> info;
  const bool asked = ssh_sftp_call(
      path,
      [&](LIBSSH2_SFTP *sftp, const std::string &remote) {
        LIBSSH2_SFTP_ATTRIBUTES entry;
        if (libssh2_sftp_lstat(sftp, remote.c_str(), &entry) == 0)
          info = link_of(sftp, remote, entry);
        else if (libssh2_sftp_last_error(sftp) == LIBSSH2_FX_NO_SUCH_FILE)
          info = SshLink{};
        return info ? 0 : -1;
      },
      "remote_dir_open_error");
  return asked ? info : std::nullopt;
}

static std::string link_text_at(LIBSSH2_SFTP *sftp, const std::string &path)
{
  char text[4096];
  const int length =
      libssh2_sftp_readlink(sftp, path.c_str(), text, sizeof(text));
  return std::string(text, length > 0 ? static_cast<std::size_t>(length) : 0);
}

static bool
stray_link_removed(LIBSSH2_SFTP *sftp, const std::string &text,
                   const std::string &at) // [SyncFileSsh.md#links-windows]
{
  return link_text_at(sftp, text) == at &&
         libssh2_sftp_unlink(sftp, text.c_str()) == 0;
}

static bool takes_files(LIBSSH2_SFTP *sftp,
                        const std::string &at) // [SyncFileSsh.md#links-refused]
{
  LIBSSH2_SFTP_HANDLE *probe = libssh2_sftp_open(
      sftp, at.c_str(),
      LIBSSH2_FXF_WRITE | LIBSSH2_FXF_CREAT | LIBSSH2_FXF_EXCL,
      LIBSSH2_SFTP_S_IRUSR | LIBSSH2_SFTP_S_IWUSR);
  if (probe == nullptr)
    return false;
  libssh2_sftp_close(probe);
  libssh2_sftp_unlink(sftp, at.c_str());
  return true;
}

static fsu::FileInfoResult link_refusal(LIBSSH2_SFTP *sftp,
                                        const std::string &at)
{
  const unsigned long refusal = libssh2_sftp_last_error(sftp);
  if (refusal == LIBSSH2_FX_OP_UNSUPPORTED)
    return fsu::FileInfoResult::LinksNotSupported;
  if (refusal == LIBSSH2_FX_PERMISSION_DENIED) // [SyncFileSsh.md#links-refused]
    return takes_files(sftp, at) ? fsu::FileInfoResult::LinksNotSupported
                                 : fsu::FileInfoResult::PermissionDenied;
  if (refusal == LIBSSH2_FX_NO_SUCH_FILE)
    return fsu::FileInfoResult::FileNotExist;
  return remote_read_only(sftp, at) ? fsu::FileInfoResult::ReadOnlyFilesystem
                                    : fsu::FileInfoResult::ErrorWriteFileInfo;
}

static int sftp_symlink(
    LIBSSH2_SFTP *sftp, const std::string &first,
    std::string
        second) // by value: libssh2 before 1.11 declares the second path as char*
{
  return libssh2_sftp_symlink(sftp, first.c_str(), second.data());
}

static fsu::FileInfoResult
created_link(LIBSSH2_SFTP *sftp, const std::string &text,
             const std::string &at) // [SyncFileSsh.md#links-windows]
{
  if (sftp_symlink(sftp, text, at) != 0)
    return link_refusal(sftp, at);
  if (link_text_at(sftp, at) == text)
    return fsu::FileInfoResult::OK;
  if (!stray_link_removed(sftp, text, at) || sftp_symlink(sftp, at, text) != 0)
    return fsu::FileInfoResult::ErrorWriteFileInfo;
  return link_text_at(sftp, at) == text
             ? fsu::FileInfoResult::OK
             : fsu::FileInfoResult::ErrorWriteFileInfo;
}

fsu::FileInfoResult
ssh_create_link(const std::wstring &text,
                const std::wstring &at) // [SyncFileSsh.md#links-windows]
{
  fsu::FileInfoResult result = fsu::FileInfoResult::ErrorWriteFileInfo;
  ssh_sftp_call(
      at,
      [&](LIBSSH2_SFTP *sftp, const std::string &remote) {
        result = created_link(sftp, util::wstring_to_string(text), remote);
        return 0;
      },
      "remote_dir_open_error");
  return result;
}

#endif
#endif
} // namespace sftp_backend

namespace {
std::optional<SshAccount>
webdav_account(const wstring &path) // [SyncFileSsh.md#webdav-dispatch]
{
  auto account = get_account_from_path(path);
  return account && cloud_store::handles(*account) ? account : std::nullopt;
}

template <typename Action>
fsu::FileInfoResult
webdav_attempt(const wstring &path,
               Action &action) // [SyncFileSsh.md#webdav-errors]
{
  try {
    action();
    return fsu::FileInfoResult::OK;
  } catch (const SshUnreachable &e) {
    log_warning(L"WebDAV: " + path + L": " + string_to_wstring(e.what()));
    return e.reason;
  } catch (const RemoteFailure &e) {
    log_error(L"WebDAV: " + path + L": " + string_to_wstring(e.what()));
    return e.reason == fsu::FileInfoResult::UnknownError
               ? fsu::FileInfoResult::ErrorWriteFileInfo
               : e.reason;
  } catch (const std::exception &e) {
    log_error(L"WebDAV: " + path + L": " + string_to_wstring(e.what()));
  }
  return fsu::FileInfoResult::ErrorWriteFileInfo;
}

template <typename Action>
fsu::FileInfoResult
webdav_refusal(const wstring &path,
               Action action) // [SyncFileSsh.md#webdav-errors]
{
  fsu::FileInfoResult refusal = webdav_attempt(path, action);
  const auto account = get_account_from_path(path);
  if (refusal == fsu::FileInfoResult::AuthenticationFailed && account &&
      oauth::forget_access_token(
          *account)) { // [SyncFileSsh.md#token-renewed-once]
    refusal = webdav_attempt(path, action);
    if (refusal == fsu::FileInfoResult::AuthenticationFailed)
      refusal = fsu::FileInfoResult::AccessTokenExpired;
  }
  if (refusal != fsu::FileInfoResult::ErrorWriteFileInfo)
    note_reason(refusal); // [SyncFileSsh.md#failure-reason]
  return refusal;
}

template <typename Action>
bool webdav_done(const wstring &path,
                 Action action) // [SyncFileSsh.md#webdav-errors]
{
  return webdav_refusal(path, action) == fsu::FileInfoResult::OK;
}

template <typename Transfer>
CopyResult webdav_copied(const wstring &path,
                         Transfer transfer) // [SyncFileSsh.md#webdav-errors]
{
  CopyResult result = CopyResult::Error;
  webdav_done(path, [&] { result = transfer(); });
  return result;
}

std::optional<webdav::Entry> webdav_stat(const SshAccount &account,
                                         const wstring &path)
{
  std::optional<webdav::Entry> entry;
  webdav_done(
      path, [&] { entry = cloud_store::stat(account, get_remote_path(path)); });
  return entry;
}

std::vector<SshDirEntry> webdav_list_dir(const SshAccount &account,
                                         const wstring &path)
{
  std::vector<SshDirEntry> entries;
  const bool listed = webdav_done(path, [&] {
    for (const webdav::Entry &entry :
         cloud_store::list(account, get_remote_path(path)))
      entries.push_back({string_to_wstring(entry.name), entry.is_directory,
                         !entry.is_directory, false, entry.size});
  });
  if (!listed) {
    const fsu::FileInfoResult reason =
        std::exchange(failure_reason, fsu::FileInfoResult::OK);
    const bool told = reason != fsu::FileInfoResult::OK;
    report_sync_refusal(
        translation::translate("remote_dir_open_error") + path +
            (told ? L" (" + fsu::make_error_message(reason) + L")" : wstring()),
        told
            ? reason
            : fsu::FileInfoResult::
                  ErrorReadFileInfo); // [SyncFileSsh.md#listing-failure-is-reported]
  }
  return entries;
}

class TemporaryFile { // [SyncFileSsh.md#webdav-through-a-local-file]
  std::filesystem::path path_ =
      std::filesystem::temp_directory_path() /
      file_name::with_timestamp_prefix("autofilesync-transfer.tmp");

public:
  TemporaryFile() = default;
  ~TemporaryFile()
  {
    std::error_code ec;
    std::filesystem::remove(path_, ec);
  }
  TemporaryFile(const TemporaryFile &) = delete;
  TemporaryFile &operator=(const TemporaryFile &) = delete;
  wstring name() const { return path_.wstring(); }
};
} // namespace

namespace {
class StreamMishap { // [SyncFileSsh.md#cloud-mishap]
  mutable std::mutex mutex_;
  std::exception_ptr first_;
  std::atomic<bool> range_ignored_{false};

public:
  void note(const std::exception_ptr &failure)
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!first_)
      first_ = failure;
  }
  void note_range_ignored() { range_ignored_ = true; }
  bool range_ignored() const { return range_ignored_; }
  [[noreturn]] void rethrow() const
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (first_)
      std::rethrow_exception(first_);
    throw http::Error("a part of the file was not transferred");
  }
};

template <typename Move>
bool guarded(StreamMishap &mishap, Move move) // [SyncFileSsh.md#cloud-mishap]
{
  try {
    return move();
  } catch (const http::RangeIgnored &) {
    mishap.note_range_ignored();
  } catch (...) {
    mishap.note(std::current_exception());
  }
  return false;
}

struct CloudStream { // [SyncFileSsh.md#cloud-segments]
  LogContext context;
  std::fstream out;
  std::ifstream in;
  explicit CloudStream(const LogContext::Text &text) : context(text) {}
};

http::Error local_failure(const char *message, const wstring &file)
{
  return http::Error(wstring_to_string(translation::translate(message) + file));
}

std::optional<CopyResult>
download_ranges(Segmenting segmenting, const SshAccount &account,
                const std::string &path, const webdav::Entry &entry,
                const wstring &dest) // [SyncFileSsh.md#cloud-segments]
{
  PartFile part(dest, entry.size);
  if (!part.open())
    throw local_failure("local_file_open_error", dest);
  const auto mishap = std::make_shared<StreamMishap>();
  const auto read = [account, path, mishap](std::fstream &out,
                                            const Segment &segment,
                                            const Progress &progress) {
    return guarded(*mishap, [&] {
      return cloud_store::download_range(account, path, out, segment.offset,
                                         segment.size, progress);
    });
  };
  segmenting.helpers.open = [read, file = part.path(),
                             text = LogContext::of_thread()]() -> Stream {
    auto stream = std::make_unique<CloudStream>(text);
    stream->out.open(file, std::ios::in | std::ios::out | std::ios::binary);
    if (!stream->out.is_open())
      return {};
    return [stream = std::move(stream), read](const Segment &segment,
                                              const Progress &progress) {
      return read(stream->out, segment, progress);
    };
  };
  const bool done =
      segments_done(entry.size, segmenting,
                    [&](const Segment &segment, const Progress &progress) {
                      return read(part.file(), segment, progress);
                    });
  if (!done && Synchronize::stopping())
    return CopyResult::Stopped;
  if (!done && mishap->range_ignored()) // [SyncFileSsh.md#range-ignored]
    return std::nullopt;
  if (!done)
    mishap->rethrow();
  if (!part.publish(dest))
    throw local_failure("local_file_write_error", dest);
  keep_local_time(dest, entry.mtime);
  return CopyResult::OK;
}

CopyResult
cloud_download(const SshAccount &account, const wstring &src,
               const wstring &dest) // [SyncFileSsh.md#cloud-segments]
{
  const std::string path = get_remote_path(src);
  const auto whole = [&] {
    return cloud_store::download(account, path, std::filesystem::path(dest));
  };
  const Segmenting segmenting = segmenting_for(src);
  if (segmenting.helpers.pool == nullptr || !cloud_store::reads_ranges(account))
    return whole();
  const auto entry = cloud_store::stat(account, path);
  if (!entry || !segmenting.wanted(entry->size))
    return whole();
  const auto ranged = download_ranges(segmenting, account, path, *entry, dest);
  return ranged ? *ranged : whole();
}

CopyResult upload_parts(Segmenting segmenting, const SshAccount &account,
                        const wstring &src, const std::string &path,
                        uint64_t size) // [SyncFileSsh.md#cloud-parts]
{
  const std::filesystem::path local(src);
  std::ifstream in(local, std::ios::binary);
  if (!in.is_open())
    throw local_failure("local_file_open_error", src);
  const uint64_t part_size =
      std::max(segmenting.policy.segment_size,
               (size + s3::MAX_PARTS - 1) / s3::MAX_PARTS);
  segmenting.policy.segment_size = part_size;
  const std::string id = s3::start_parts(local, account, path);
  const auto mishap = std::make_shared<StreamMishap>();
  const auto etags = std::make_shared<std::vector<std::string>>(
      static_cast<std::size_t>((size + part_size - 1) / part_size));
  const auto send = [account, path, id, part_size, mishap,
                     etags](std::ifstream &file, const Segment &segment,
                            const Progress &progress) {
    return guarded(*mishap, [&] {
      const auto at = static_cast<std::size_t>(segment.offset / part_size);
      const auto etag =
          s3::send_part(account, path, id, static_cast<int>(at) + 1, file,
                        segment.offset, segment.size, progress);
      if (etag)
        (*etags)[at] = *etag; // every part has a place of its own
      return etag.has_value();
    });
  };
  segmenting.helpers.open = [send, local,
                             text = LogContext::of_thread()]() -> Stream {
    auto stream = std::make_unique<CloudStream>(text);
    stream->in.open(local, std::ios::binary);
    if (!stream->in.is_open())
      return {};
    return [stream = std::move(stream), send](const Segment &segment,
                                              const Progress &progress) {
      return send(stream->in, segment, progress);
    };
  };
  const bool done = segments_done(
      size, segmenting, [&](const Segment &segment, const Progress &progress) {
        return send(in, segment, progress);
      });
  try {
    if (done) {
      s3::finish_parts(account, path, id, *etags);
      return CopyResult::OK;
    }
  } catch (...) {
    s3::abandon_parts(account, path, id);
    throw;
  }
  s3::abandon_parts(account, path, id);
  if (Synchronize::stopping())
    return CopyResult::Stopped;
  mishap->rethrow();
}

CopyResult cloud_upload(const wstring &src, const SshAccount &account,
                        const wstring &dest) // [SyncFileSsh.md#cloud-parts]
{
  const std::string path = get_remote_path(dest);
  const Segmenting segmenting = segmenting_for(dest);
  const uint64_t size = local_size_of(src);
  if (!cloud_store::uploads_parts(account) || !segmenting.wanted(size))
    return cloud_store::upload(std::filesystem::path(src), account, path);
  return upload_parts(segmenting, account, src, path, size);
}
} // namespace

bool ssh_copy_kept_target() // [SyncFileSsh.md#target-kept]
{
  return target_kept;
}

CopyResult copy_ssh_to_fs(const wstring &src, const wstring &dest)
{
  const auto account = webdav_account(src);
  if (!account)
    return sftp_backend::copy_ssh_to_fs(src, dest);
  return webdav_copied(src,
                       [&] { return cloud_download(*account, src, dest); });
}

CopyResult copy_fs_to_ssh(const wstring &src, const wstring &dest)
{
  target_kept = true; // [SyncFileSsh.md#target-kept]
  const auto account = webdav_account(dest);
  if (!account)
    return sftp_backend::copy_fs_to_ssh(src, dest);
  target_kept = cloud_store::replaces_whole(*account);
  return webdav_copied(dest, [&] { return cloud_upload(src, *account, dest); });
}

CopyResult copy_ssh_to_ssh(
    const wstring &src,
    const wstring &dest) // [SyncFileSsh.md#webdav-through-a-local-file]
{
  target_kept = true; // [SyncFileSsh.md#target-kept]
  if (!webdav_account(src) && !webdav_account(dest))
    return sftp_backend::copy_ssh_to_ssh(src, dest);
  const TemporaryFile local;
  const CopyResult fetched = copy_ssh_to_fs(src, local.name());
  return fetched == CopyResult::OK ? copy_fs_to_ssh(local.name(), dest)
                                   : fetched;
}

bool ssh_exists(const std::wstring &path)
{
  const auto account = webdav_account(path);
  return account ? webdav_stat(*account, path).has_value()
                 : sftp_backend::ssh_exists(path);
}

bool ssh_is_directory(const std::wstring &path)
{
  const auto account = webdav_account(path);
  if (!account)
    return sftp_backend::ssh_is_directory(path);
  const auto entry = webdav_stat(*account, path);
  return entry && entry->is_directory;
}

bool ssh_mkdir(const std::wstring &path)
{
  const auto account = webdav_account(path);
  return account ? webdav_done(path,
                               [&] {
                                 cloud_store::make_directory(
                                     *account, get_remote_path(path));
                               })
                 : sftp_backend::ssh_mkdir(path);
}

fsu::FileInfoResult
ssh_remove_refusal(const std::wstring &path) // [SyncFileSsh.md#removal-refusal]
{
  const auto account = webdav_account(path);
  return account ? webdav_refusal(path,
                                  [&] {
                                    cloud_store::remove(*account,
                                                        get_remote_path(path));
                                  })
                 : sftp_backend::ssh_remove_refusal(path);
}

bool ssh_remove_file(const std::wstring &path)
{
  return ssh_remove_refusal(path) == fsu::FileInfoResult::OK;
}

bool ssh_read_only_filesystem(
    const std::wstring &path) // [SyncFileSsh.md#ssh_read_only_filesystem]
{
  return !webdav_account(path) && sftp_backend::ssh_read_only_filesystem(path);
}

fsu::FileInfoResult ssh_take_failure_reason() // [SyncFileSsh.md#failure-reason]
{
  return std::exchange(failure_reason, fsu::FileInfoResult::OK);
}

#ifdef _TEST
static std::optional<uint64_t> ssh_room_for_test;

void set_ssh_room_for_test(
    std::optional<uint64_t> bytes) // [SyncFileSsh.md#ssh_room_for]
{
  ssh_room_for_test = bytes;
}
#endif

std::optional<uint64_t>
ssh_room_for(const std::wstring &file,
             bool old_file_stays) // [SyncFileSsh.md#ssh_room_for]
{
#ifdef _TEST
  if (ssh_room_for_test)
    return ssh_room_for_test;
#endif
  return webdav_account(file)
             ? std::nullopt
             : sftp_backend::ssh_room_for(file, old_file_stays);
}

fsu::FileInfoResult
ssh_rmdir_refusal(const std::wstring &path) // [SyncFileSsh.md#removal-refusal]
{
  const auto account = webdav_account(path);
  return account ? webdav_refusal(path,
                                  [&] {
                                    cloud_store::remove(*account,
                                                        get_remote_path(path));
                                  })
                 : sftp_backend::ssh_rmdir_refusal(path);
}

bool ssh_rmdir(const std::wstring &path)
{
  return ssh_rmdir_refusal(path) == fsu::FileInfoResult::OK;
}

bool ssh_rename(const std::wstring &from, const std::wstring &to)
{
  const auto account = webdav_account(from);
  return account
             ? webdav_done(from,
                           [&] {
                             cloud_store::move(*account, get_remote_path(from),
                                               get_remote_path(to));
                           })
             : sftp_backend::ssh_rename(from, to);
}

std::vector<SshDirEntry> ssh_list_dir(const std::wstring &path)
{
  const auto account = webdav_account(path);
  return account ? webdav_list_dir(*account, path)
                 : sftp_backend::ssh_list_dir(path);
}

bool ssh_keeps_links(const std::wstring &path) // [SyncFileSsh.md#links]
{
  return !webdav_account(path).has_value();
}

std::optional<SshLink>
ssh_link_info(const std::wstring &path) // [SyncFileSsh.md#links]
{
  return webdav_account(path) ? std::nullopt
                              : sftp_backend::ssh_link_info(path);
}

std::optional<std::wstring>
ssh_real_path(const std::wstring &path) // [SyncFileSsh.md#real-path]
{
  return webdav_account(path) ? std::nullopt
                              : sftp_backend::ssh_real_path(path);
}

fsu::FileInfoResult
ssh_create_link(const std::wstring &text,
                const std::wstring &at) // [SyncFileSsh.md#links]
{
  return webdav_account(at) ? fsu::FileInfoResult::LinksNotSupported
                            : sftp_backend::ssh_create_link(text, at);
}

bool ssh_mkdir_p(const std::wstring &path) // [SyncFileSsh.md#ssh_mkdir_p]
{
  failure_reason = fsu::FileInfoResult::
      OK; // [SyncFileSsh.md#no-repeated-logins] only what this question says counts
  if (ssh_exists(path))
    return true;
  if (reach_of(failure_reason) ==
      Reach::Item) // [SyncFileSsh.md#no-repeated-logins]
    return false;
  const std::size_t slash = path.find_last_of(L'/');
  const std::size_t root = path.find(L':') + 1;
  if (slash != std::wstring::npos && slash > root &&
      !ssh_mkdir_p(path.substr(0, slash)))
    return false;
  return ssh_mkdir(path);
}

} // namespace AFS_Core

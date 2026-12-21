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
#include <mutex>
#include <sstream>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#ifdef _WIN32
#include <winsock2.h> // AfsCommon.h defines _WINSOCKAPI_, so curl.h would not include it itself
#endif
#include <curl/curl.h>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ctime>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
module afs_core.http_client;
import afs_core.transfer_limit;
import afs_core.ssh_unreachable;
import afs_core.synchronize;
import utilities.str_util;

namespace AFS_Core {

namespace http {

namespace {
constexpr long CONNECT_TIMEOUT_SECONDS = 15;
constexpr long STALL_SECONDS = 60;   // [HttpClient.md#timeouts]
constexpr uint64_t MIN_BLOCK = 1024; // [HttpClient.md#limited-block]
constexpr uint64_t MAX_BLOCK = CURL_MAX_WRITE_SIZE;

uint64_t limited_block() // [HttpClient.md#limited-block]
{
  const uint64_t limit = transfer_limit::bytes_per_second();
  return limit == 0 ? std::numeric_limits<uint64_t>::max()
                    : std::clamp(limit, MIN_BLOCK, MAX_BLOCK);
}

struct ThreadHandle { // [HttpClient.md#connection-reuse]
  CURL *curl;
  ThreadHandle()
  {
    static std::once_flag initialised;
    std::call_once(initialised, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
    curl = curl_easy_init();
  }
  ~ThreadHandle()
  {
    if (curl != nullptr)
      curl_easy_cleanup(curl);
  }
  ThreadHandle(const ThreadHandle &) = delete;
  ThreadHandle &operator=(const ThreadHandle &) = delete;
};

std::string reason_in(const std::string &response) // [HttpClient.md#reason]
{
  boost::property_tree::ptree answer;
  std::istringstream json(response);
  try {
    boost::property_tree::read_json(json, answer);
  } catch (const boost::property_tree::json_parser_error &) {
    return "";
  }
  for (const char *key : {"error.message", "error_description", "error_summary",
                          "message", "error"})
    if (const auto reason = answer.get_optional<std::string>(key);
        reason && !reason->empty())
      return *reason;
  return "";
}

CURL *thread_handle(bool reset)
{
  thread_local ThreadHandle handle;
  if (handle.curl == nullptr)
    throw Error("libcurl could not be initialised");
  if (reset)
    curl_easy_reset(handle.curl);
  return handle.curl;
}

std::size_t append_response(char *data, std::size_t size, std::size_t count,
                            void *response)
{
  static_cast<std::string *>(response)->append(data, size * count);
  return size * count;
}

std::size_t write_file(char *data, std::size_t size, std::size_t count,
                       void *file)
{
  auto *out = static_cast<std::ofstream *>(file);
  if (!out->write(data, static_cast<std::streamsize>(size * count)))
    return 0;
  transfer_limit::spend(size * count); // [HttpClient.md#transfer-limit]
  return size * count;
}

int transfer_progress(void *offset, curl_off_t, curl_off_t downloaded,
                      curl_off_t, curl_off_t uploaded) // [HttpClient.md#stop]
{
  if (offset != nullptr && downloaded + uploaded > 0)
    Synchronize::report_copied_bytes(
        *static_cast<std::uintmax_t *>(offset) +
        static_cast<uint64_t>(downloaded + uploaded));
  return Synchronize::stopping() ? 1 : 0;
}

bool unreachable(CURLcode code) // [HttpClient.md#errors]
{
  return code == CURLE_COULDNT_RESOLVE_HOST ||
         code == CURLE_COULDNT_RESOLVE_PROXY || code == CURLE_COULDNT_CONNECT ||
         code == CURLE_OPERATION_TIMEDOUT || code == CURLE_SSL_CONNECT_ERROR;
}

} // namespace

fsu::FileInfoResult transport_reason(int curl_code) // [HttpClient.md#errors]
{
  switch (curl_code) {
  case CURLE_PEER_FAILED_VERIFICATION:
  case CURLE_SSL_ISSUER_ERROR:
  case CURLE_SSL_PINNEDPUBKEYNOTMATCH:
  case CURLE_SSL_INVALIDCERTSTATUS:
    return fsu::FileInfoResult::ServerNotTrusted;
  case CURLE_COULDNT_RESOLVE_HOST:
  case CURLE_COULDNT_RESOLVE_PROXY:
    return fsu::FileInfoResult::NetworkUnavailable;
  case CURLE_OPERATION_TIMEDOUT:
    return fsu::FileInfoResult::ConnectionTimeout;
  case CURLE_COULDNT_CONNECT:
  case CURLE_SSL_CONNECT_ERROR:
    return fsu::FileInfoResult::ServerUnreachable;
  case CURLE_SEND_ERROR:
  case CURLE_RECV_ERROR:
  case CURLE_PARTIAL_FILE:
  case CURLE_GOT_NOTHING:
    return fsu::FileInfoResult::ConnectionLost;
  default:
    return fsu::FileInfoResult::UnknownError;
  }
}

namespace {
bool names_a_full_store(const std::string &answer) // [HttpClient.md#reason_of]
{
  const std::string text = util::lowercase(answer);
  for (const char *sign :
       {"insufficient_space", "insufficient storage", "storagequotaexceeded",
        "quotalimitreached", "quotaexceeded", "quota exceeded"})
    if (text.find(sign) != std::string::npos)
      return true;
  return false;
}

CURL *handle_of(void *curl) { return static_cast<CURL *>(curl); }

void watch_transfer(CURL *curl, std::uintmax_t *offset)
{
  curl_easy_setopt(curl, CURLOPT_XFERINFODATA, offset);
  curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
  curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, transfer_progress);
}
} // namespace

struct Request::UploadReader { // [HttpClient.md#transfers]
  static std::size_t read(char *buffer, std::size_t size, std::size_t count,
                          void *source)
  {
    auto *upload = static_cast<UploadSource *>(source);
    const std::uintmax_t wanted = std::min<std::uintmax_t>(
        {size * count, upload->remaining,
         limited_block()}); // [HttpClient.md#limited-block]
    upload->file->read(buffer, static_cast<std::streamsize>(wanted));
    if (upload->file->bad())
      return CURL_READFUNC_ABORT;
    const auto read = static_cast<std::size_t>(upload->file->gcount());
    upload->remaining -= read;
    transfer_limit::spend(read); // [HttpClient.md#transfer-limit]
    const std::uintmax_t sent = upload->size - upload->remaining;
    if (upload->progress != nullptr &&
        sent > upload->reported) { // [HttpClient.md#parts]
      (*upload->progress)(sent - upload->reported);
      upload->reported = sent;
    }
    return read;
  }
  static int seek(void *source, curl_off_t offset,
                  int origin) // [HttpClient.md#rewind]
  {
    auto *upload = static_cast<UploadSource *>(source);
    if (origin != SEEK_SET || offset < 0 ||
        static_cast<std::uintmax_t>(offset) > upload->size)
      return CURL_SEEKFUNC_CANTSEEK;
    upload->file->clear();
    if (!upload->file->seekg(upload->start +
                             static_cast<std::streamoff>(offset)))
      return CURL_SEEKFUNC_FAIL;
    upload->remaining = upload->size - static_cast<std::uintmax_t>(offset);
    return CURL_SEEKFUNC_OK;
  }
};

struct Request::RangeWriter { // [HttpClient.md#ranges]
  static std::size_t write(char *data, std::size_t size, std::size_t count,
                           void *context)
  {
    auto *sink = static_cast<RangeSink *>(context);
    const std::uint64_t bytes = size * count;
    long status = 0;
    curl_easy_getinfo(handle_of(sink->curl), CURLINFO_RESPONSE_CODE, &status);
    sink->ignored = status != PARTIAL_CONTENT;
    if (bytes == 0)
      return 0;
    if (sink->ignored || bytes > sink->remaining ||
        !sink->file->write(data, static_cast<std::streamsize>(bytes)))
      return 0; // any count but the one given ends the transfer
    sink->remaining -= bytes;
    transfer_limit::spend(bytes); // [HttpClient.md#transfer-limit]
    (*sink->progress)(bytes);
    return bytes;
  }
};

std::time_t parse_date(const std::string &text)
{
  return curl_getdate(text.c_str(), nullptr);
}

Request::Request(const std::string &url, const char *method)
    : curl_(thread_handle(true)), url_(url)
{
  CURL *curl = handle_of(curl_);
  curl_easy_setopt(curl, CURLOPT_URL, url_.c_str());
  curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method);
  curl_easy_setopt(curl, CURLOPT_USERAGENT, "AutoFileSync");
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, CONNECT_TIMEOUT_SECONDS);
  curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
  curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, STALL_SECONDS);
  curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error_);
  curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, append_response);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response_);
}

Request::~Request()
{
  curl_slist_free_all(static_cast<curl_slist *>(headers_));
}

void Request::basic_auth(const std::string &user, const std::string &password)
{
  curl_easy_setopt(handle_of(curl_), CURLOPT_USERNAME, user.c_str());
  curl_easy_setopt(handle_of(curl_), CURLOPT_PASSWORD, password.c_str());
  curl_easy_setopt(handle_of(curl_), CURLOPT_HTTPAUTH,
                   static_cast<long>(CURLAUTH_BASIC));
}

void Request::bearer(const std::string &token)
{
  header("Authorization: Bearer " + token);
}

void Request::header(const std::string &line)
{
  headers_ =
      curl_slist_append(static_cast<curl_slist *>(headers_), line.c_str());
}

void Request::body(const std::string &content)
{
  body_ = content;
  curl_easy_setopt(handle_of(curl_), CURLOPT_POSTFIELDS, body_.c_str());
  curl_easy_setopt(handle_of(curl_), CURLOPT_POSTFIELDSIZE_LARGE,
                   static_cast<curl_off_t>(body_.size()));
}

void Request::download_to(std::ofstream &file)
{
  CURL *curl = handle_of(curl_);
  curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
  curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt(curl, CURLOPT_FILETIME, 1L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_file);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &file);
  curl_easy_setopt(
      curl, CURLOPT_BUFFERSIZE,
      static_cast<long>(std::min(limited_block(),
                                 MAX_BLOCK))); // [HttpClient.md#limited-block]
  watch_transfer(curl, &progress_offset_);
}

void Request::download_range(std::fstream &file, std::uint64_t offset,
                             std::uint64_t size, const Progress &progress)
{
  CURL *curl = handle_of(curl_);
  progress_ = progress;
  file.clear();
  file.seekp(static_cast<std::streamoff>(offset));
  range_ = {&file, size, &progress_, curl_, false};
  header("Range: bytes=" + std::to_string(offset) + "-" +
         std::to_string(offset + size - 1));
  curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
  curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, RangeWriter::write);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &range_);
  curl_easy_setopt(
      curl, CURLOPT_BUFFERSIZE,
      static_cast<long>(std::min(limited_block(),
                                 MAX_BLOCK))); // [HttpClient.md#limited-block]
  watch_transfer(curl, nullptr);
}

bool Request::perform_range()
{
  const auto status = perform();
  if (!status)
    return false;
  if (range_.ignored && *status == OK)
    throw RangeIgnored(url_);
  expect_success(status);
  if (*status != PARTIAL_CONTENT || range_.remaining > 0 ||
      !range_.file->flush())
    throw Error("the part of the file did not arrive whole: " + url_);
  return true;
}

void Request::upload_part(std::ifstream &file, std::uint64_t offset,
                          std::uint64_t size, const Progress &progress)
{
  progress_ = progress;
  file.clear();
  file.seekg(static_cast<std::streamoff>(offset));
  upload_from(file, size);
  upload_.progress = &progress_;
  watch_transfer(handle_of(curl_), nullptr);
}

void Request::upload_from(std::ifstream &file, std::uintmax_t size,
                          std::uintmax_t already_sent)
{
  CURL *curl = handle_of(curl_);
  header("Expect:"); // [HttpClient.md#transfers]
  curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);
  upload_ = {&file, size, size, static_cast<std::streamoff>(file.tellg())};
  progress_offset_ = already_sent;
  curl_easy_setopt(curl, CURLOPT_READFUNCTION, UploadReader::read);
  curl_easy_setopt(curl, CURLOPT_READDATA, &upload_);
  curl_easy_setopt(curl, CURLOPT_SEEKFUNCTION, UploadReader::seek);
  curl_easy_setopt(curl, CURLOPT_SEEKDATA, &upload_);
  curl_easy_setopt(curl, CURLOPT_INFILESIZE_LARGE,
                   static_cast<curl_off_t>(size));
  watch_transfer(curl, &progress_offset_);
}

void Request::on_header(HeaderCallback callback, void *context)
{
  curl_easy_setopt(handle_of(curl_), CURLOPT_HEADERFUNCTION, callback);
  curl_easy_setopt(handle_of(curl_), CURLOPT_HEADERDATA, context);
}

void Request::without_body()
{
  curl_easy_setopt(handle_of(curl_), CURLOPT_NOBODY, 1L);
}

std::optional<long> Request::perform()
{
  CURL *curl = handle_of(curl_);
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER,
                   static_cast<curl_slist *>(headers_));
  const CURLcode code = curl_easy_perform(curl);
  if (code == CURLE_ABORTED_BY_CALLBACK && Synchronize::stopping())
    return std::nullopt;
  const bool range_refused =
      code == CURLE_WRITE_ERROR && range_.ignored; // [HttpClient.md#ranges]
  const std::string reason = error_[0] != 0 ? error_ : curl_easy_strerror(code);
  if (unreachable(code))
    throw SshUnreachable(reason, transport_reason(code));
  if (code != CURLE_OK && !range_refused)
    throw Error(reason, transport_reason(code));
  long status = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
  return status;
}

std::optional<std::time_t> Request::file_time() const
{
  curl_off_t modified = -1;
  curl_easy_getinfo(handle_of(curl_), CURLINFO_FILETIME_T, &modified);
  return modified > 0
             ? std::optional<std::time_t>(static_cast<std::time_t>(modified))
             : std::nullopt;
}

fsu::FileInfoResult
reason_of(long status, const std::string &answer) // [HttpClient.md#reason_of]
{
  constexpr long FORBIDDEN = 403, CONFLICT = 409, METHOD_NOT_ALLOWED = 405,
                 TOO_LARGE = 413, URI_TOO_LONG = 414, TOO_MANY_REQUESTS = 429,
                 NOT_IMPLEMENTED = 501, BAD_GATEWAY = 502,
                 SERVICE_UNAVAILABLE = 503, GATEWAY_TIMEOUT = 504,
                 INSUFFICIENT_STORAGE = 507;
  if (status == INSUFFICIENT_STORAGE ||
      ((status == FORBIDDEN || status == CONFLICT || status == TOO_LARGE) &&
       names_a_full_store(answer)))
    return fsu::FileInfoResult::RemoteStorageFull;
  switch (status) {
  case UNAUTHORIZED:
    return fsu::FileInfoResult::AuthenticationFailed;
  case FORBIDDEN:
    return fsu::FileInfoResult::PermissionDenied;
  case NOT_FOUND:
    return fsu::FileInfoResult::FileNotExist;
  case METHOD_NOT_ALLOWED:
  case NOT_IMPLEMENTED:
    return fsu::FileInfoResult::UnsupportedOperation;
  case TOO_LARGE:
    return fsu::FileInfoResult::FileTooLarge;
  case URI_TOO_LONG:
    return fsu::FileInfoResult::PathTooLong;
  case TOO_MANY_REQUESTS:
  case BAD_GATEWAY:
  case SERVICE_UNAVAILABLE:
  case GATEWAY_TIMEOUT:
    return fsu::FileInfoResult::ServerUnavailable;
  default:
    return fsu::FileInfoResult::UnknownError;
  }
}

void Request::fail(long status) const
{
  const std::string reason = reason_in(response_);
  throw Error("HTTP " + std::to_string(status) +
                  (reason.empty() ? " " : ": " + reason + " ") + url_,
              reason_of(status, response_)); // [HttpClient.md#reason]
}

void Request::expect_success(std::optional<long> status) const
{
  if (status && (*status < OK || *status >= MULTIPLE_CHOICES))
    fail(*status);
}

} // namespace http

} // namespace AFS_Core

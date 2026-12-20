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
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
export module afs_core.http_client;
export import afs_core.ssh_unreachable;

export namespace AFS_Core {

namespace http { // [HttpClient.md#http]

inline constexpr long OK = 200;
inline constexpr long MULTIPLE_CHOICES = 300;
inline constexpr long UNAUTHORIZED = 401;
inline constexpr long NOT_FOUND = 404;

struct Error : RemoteFailure { // [HttpClient.md#errors]
  explicit Error(const std::string &message,
                 Utilities::FilesystemUtil::FileInfoResult why =
                     Utilities::FilesystemUtil::FileInfoResult::UnknownError)
      : RemoteFailure(why, message)
  {
  }
};

Utilities::FilesystemUtil::FileInfoResult
reason_of(long status, const std::string &answer); // [HttpClient.md#reason_of]
Utilities::FilesystemUtil::FileInfoResult
transport_reason(int curl_code); // [HttpClient.md#errors]

using HeaderCallback = std::size_t (*)(char *data, std::size_t size,
                                       std::size_t count, void *context);

std::time_t parse_date(const std::string &text);

class Request { // [HttpClient.md#Request]
  void *curl_;
  void *headers_ = nullptr;
  std::string url_;
  std::string body_;
  std::string response_;
  char error_[256] = {};
  struct UploadSource { // [HttpClient.md#transfers]
    std::ifstream *file = nullptr;
    std::uintmax_t remaining = 0;
    std::uintmax_t size = 0;
    std::streamoff start = 0; // [HttpClient.md#rewind]
  } upload_;
  std::uintmax_t progress_offset_ = 0;

public:
  Request(const std::string &url, const char *method);
  ~Request();
  Request(const Request &) = delete;
  Request &operator=(const Request &) = delete;
  const std::string &url() const { return url_; }
  const std::string &response() const { return response_; }
  void basic_auth(const std::string &user, const std::string &password);
  void bearer(const std::string &token);
  void header(const std::string &line);
  void body(const std::string &content);
  void download_to(std::ofstream &file); // [HttpClient.md#transfers]
  void upload_from(std::ifstream &file, std::uintmax_t size,
                   std::uintmax_t already_sent = 0);
  struct UploadReader;
  void on_header(HeaderCallback callback, void *context);
  void without_body();           // [HttpClient.md#without_body]
  std::optional<long> perform(); // [HttpClient.md#perform]
  std::optional<std::time_t> file_time() const;
  [[noreturn]] void fail(long status) const;
  void expect_success(std::optional<long> status) const;
};

} // namespace http

} // namespace AFS_Core

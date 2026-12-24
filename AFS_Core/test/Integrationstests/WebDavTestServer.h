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
#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace tu {

class PythonTestServer { // [WebDavTestServer.md#PythonTestServer]
public:
  PythonTestServer(const std::string &script_name,
                   const std::vector<std::string> &arguments);
  ~PythonTestServer();
  PythonTestServer(const PythonTestServer &) = delete;
  PythonTestServer &operator=(const PythonTestServer &) = delete;
  bool running() const { return port_ > 0; }
  std::string url() const
  {
    return "http://127.0.0.1:" + std::to_string(port_);
  }

private:
#ifdef _WIN32
  void *process_ = nullptr;
  void *job_ = nullptr; // [WebDavTestServer.md#windows-job]
#else
  int process_ = -1;
#endif
  int port_ = 0;
};

class WebDavTestServer
    : public PythonTestServer { // [WebDavTestServer.md#WebDavTestServer]
public:
  static constexpr char USER[] = "anna";
  static constexpr char PASSWORD[] = "geheim";
  static constexpr char NEXTCLOUD_PREFIX[] =
      "/remote.php/dav/files/anna"; // [WebDavTestServer.md#nextcloud-layout]
  WebDavTestServer(const std::filesystem::path &root, bool keep_mtime,
                   bool nextcloud_layout = false,
                   bool ranges = true); // [WebDavTestServer.md#ranges]
};

class GoogleDriveTestServer
    : public PythonTestServer { // [WebDavTestServer.md#GoogleDriveTestServer]
public:
  static constexpr char CLIENT_ID[] = "test-client";
  static constexpr char CLIENT_SECRET[] = "test-secret";
  static constexpr char REFRESH_TOKEN[] = "refresh-ok";
  explicit GoogleDriveTestServer(int page_size = 0);
};

class OneDriveTestServer
    : public PythonTestServer { // [WebDavTestServer.md#OneDriveTestServer]
public:
  static constexpr char CLIENT_ID[] = "test-client";
  static constexpr char REFRESH_TOKEN[] = "refresh-ok";
  explicit OneDriveTestServer(int page_size = 0);
};

class DropboxTestServer
    : public PythonTestServer { // [WebDavTestServer.md#DropboxTestServer]
public:
  static constexpr char APP_KEY[] = "test-app-key";
  static constexpr char REFRESH_TOKEN[] = "refresh-ok";
  explicit DropboxTestServer(int page_size = 0);
};

class S3TestServer
    : public PythonTestServer { // [WebDavTestServer.md#S3TestServer]
public:
  static constexpr char ACCESS_KEY[] = "AKIATESTTESTTEST";
  static constexpr char SECRET_KEY[] = "test-secret-key/with+signs";
  static constexpr char REGION[] = "eu-test-1";
  static constexpr char BUCKET[] = "sicherung";
  explicit S3TestServer(int page_size = 0);
};

class SshFaultProxy
    : public PythonTestServer { // [WebDavTestServer.md#SshFaultProxy]
public:
  SshFaultProxy();
};

void visit_like_a_browser(
    const std::string &url); // [WebDavTestServer.md#visit_like_a_browser]

} // namespace tu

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
#include <cstdint>
#include <string>
export module afs_core.ssh_account;

export namespace AFS_Core {

enum class CloudDrive {
  None,
  GoogleDrive,
  OneDrive,
  Dropbox,
  S3,
  Computer
}; // [SshAccount.md#cloud_drive_]

class SshAccount {
  std::string name_;
  std::string user_;
  std::string host_;
  std::string password_;
  uint16_t port_ = 22;
  std::string host_key_;        // [SshAccount.md#host_key_]
  std::string key_file_;        // [SshAccount.md#key_file_]
  std::string sealed_password_; // [SshAccount.md#sealed_password_]
  std::string url_;             // [SshAccount.md#url_]
  CloudDrive cloud_drive_ = CloudDrive::None; // [SshAccount.md#cloud_drive_]
  std::string region_;                        // [SshAccount.md#s3]
  void set_cloud_drive(CloudDrive drive, bool on)
  {
    cloud_drive_ = on                      ? drive
                   : cloud_drive_ == drive ? CloudDrive::None
                                           : cloud_drive_;
  }

public:
  const std::string &name() const;
  const std::string &user() const;
  const std::string &host() const;
  const std::string &password() const;
  uint16_t port() const { return port_; }
  const std::string &host_key() const { return host_key_; }
  const std::string &key_file() const { return key_file_; }
  const std::string &sealed_password() const { return sealed_password_; }
  const std::string &url() const { return url_; }
  bool webdav() const
  {
    return !url_.empty() && cloud_drive_ == CloudDrive::None;
  } // [SshAccount.md#url_]
  bool one_drive() const
  {
    return cloud_drive_ == CloudDrive::OneDrive;
  } // [SshAccount.md#one_drive_]
  bool google_drive() const
  {
    return cloud_drive_ == CloudDrive::GoogleDrive;
  } // [SshAccount.md#google_drive_]
  bool dropbox() const
  {
    return cloud_drive_ == CloudDrive::Dropbox;
  } // [SshAccount.md#dropbox]
  bool s3() const
  {
    return cloud_drive_ == CloudDrive::S3;
  } // [SshAccount.md#s3]
  bool computer() const
  {
    return cloud_drive_ == CloudDrive::Computer;
  } // [SshAccount.md#computer]
  const std::string &region() const { return region_; }

  void set_name(const std::string &name);
  void set_user(const std::string &user);
  void set_host(const std::string &host);
  void set_password(const std::string &password);
  void set_port(uint16_t port) { port_ = port; }
  void set_host_key(const std::string &key) { host_key_ = key; }
  void set_key_file(const std::string &file) { key_file_ = file; }
  void set_sealed_password(const std::string &ciphertext)
  {
    sealed_password_ = ciphertext;
  }
  void set_url(const std::string &url) { url_ = url; }
  void set_google_drive(bool on)
  {
    set_cloud_drive(CloudDrive::GoogleDrive, on);
  }
  void set_one_drive(bool on) { set_cloud_drive(CloudDrive::OneDrive, on); }
  void set_dropbox(bool on) { set_cloud_drive(CloudDrive::Dropbox, on); }
  void set_s3(bool on) { set_cloud_drive(CloudDrive::S3, on); }
  void set_computer(bool on) { set_cloud_drive(CloudDrive::Computer, on); }
  void set_region(const std::string &region) { region_ = region; }
};

} // namespace AFS_Core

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
#include "AfsCommon.h"
#ifdef _UNIX
#include "FileUtil.h"
#include "SshTest.h"
#include "SshTestKey.h"
#include "SyncRunner.h"
#include "TestPaths.h"
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
import afs_core.config;
import afs_core.copy_log;
import afs_core.sftp_connection;
import afs_core.ssh_login;
import afs_core.sync_file_ssh;
import afs_core.synchronize;
import utilities.str_util;

using namespace AFS_Core;
using namespace SSHTest;

namespace {

namespace fs = std::filesystem;

const std::string KEY_ACCOUNT = "afs_login_key";
const char AUTHORIZED_KEYS[] = ".ssh/authorized_keys";
const char PASSPHRASE[] = "sesam oeffne dich";

std::string
generate_key(const fs::path &file,
             const char *passphrase) // [SshLoginTests.md#generate_key]
{
  ssh_key key = nullptr;
  char *public_half = nullptr;
  EXPECT_EQ(SSHTest::new_key(SSH_KEYTYPE_ED25519, &key), SSH_OK);
  EXPECT_EQ(ssh_pki_export_privkey_file(key, passphrase, nullptr, nullptr,
                                        file.c_str()),
            SSH_OK);
  EXPECT_EQ(ssh_pki_export_pubkey_base64(key, &public_half), SSH_OK);
  const std::string line = std::string("ssh-ed25519 ") +
                           (public_half != nullptr ? public_half : "") +
                           " autofilesync-test";
  ssh_string_free_char(public_half);
  ssh_key_free(key);
  return line;
}

SshAccount account_of(const std::string &name, const fs::path &key_file,
                      const std::string &password)
{
  SshAccount account;
  account.set_name(name);
  account.set_user(SSH_USER);
  account.set_host(SSH_HOST);
  account.set_password(password);
  account.set_key_file(key_file.string());
  return account;
}

class AuthorizedKeys { // [SshLoginTests.md#AuthorizedKeys]
  SftpConnection connection_{account_of("afs_login_setup", {}, SSH_PASSWORD)};
  const bool had_directory_ = connection_.stat(".ssh") != nullptr;
  const std::optional<std::string> before_ = read();

  std::optional<std::string> read() const
  {
    const SftpFile file = connection_.open(AUTHORIZED_KEYS, O_RDONLY, 0);
    if (!file)
      return std::nullopt;
    std::string content;
    char block[4096];
    for (ssize_t got; (got = sftp_read(file.get(), block, sizeof block)) > 0;)
      content.append(block, static_cast<std::size_t>(got));
    return content;
  }

  void write(const std::string &content) const
  {
    const SftpFile file =
        connection_.open(AUTHORIZED_KEYS, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    ASSERT_TRUE(file)
        << "authorized_keys des SSH-Testbenutzers laesst sich nicht schreiben: "
        << connection_.error();
    ASSERT_EQ(sftp_write(file.get(), content.data(), content.size()),
              static_cast<ssize_t>(content.size()));
  }

public:
  explicit AuthorizedKeys(const std::string &lines)
  {
    if (!had_directory_)
      sftp_mkdir(connection_.sftp(), ".ssh", 0700);
    write(before_.value_or("") + lines);
  }
  AuthorizedKeys(const AuthorizedKeys &) = delete;
  AuthorizedKeys &operator=(const AuthorizedKeys &) = delete;
  ~AuthorizedKeys()
  {
    if (before_)
      write(*before_);
    else
      sftp_unlink(connection_.sftp(), AUTHORIZED_KEYS);
    if (!had_directory_)
      sftp_rmdir(connection_.sftp(), ".ssh");
  }
};

class SshKeyFileTest
    : public ::testing::Test { // [SshLoginTests.md#SshKeyFileTest]
protected:
  const fs::path root_ =
      fs::path(tu::test_temp_dir()) /
      ("ssh_login_" + std::to_string(TestPaths::process_id()));
  const fs::path plain_key_ = root_ / "id_plain";
  const fs::path locked_key_ = root_ / "id_locked";
  std::string plain_line_, locked_line_;

  void SetUp() override
  {
    fs::remove_all(root_);
    fs::create_directories(root_);
    plain_line_ = generate_key(plain_key_, nullptr);
    locked_line_ = generate_key(locked_key_, PASSPHRASE);
  }

  void TearDown() override
  {
    std::error_code ec;
    fs::remove_all(root_, ec);
  }

  static std::optional<std::string> refusal(const fs::path &key_file,
                                            const std::string &passphrase = "")
  {
    return ssh_login::key_file_refusal(
        account_of("afs_login_probe", key_file, passphrase));
  }
};

class SshLoginTest : public SshKeyFileTest { // [SshLoginTests.md#SshLoginTest]
protected:
  const fs::path local_dir_ = root_ / "lokal";
  const fs::path server_dir_ = root_ / "server";

  void SetUp() override
  {
    SKIP_WITHOUT_SSH_SERVER();
    SshKeyFileTest::SetUp();
    fs::create_directories(local_dir_);
    fs::create_directories(server_dir_);
    fs::permissions(root_, fs::perms::owner_all | fs::perms::group_exec |
                               fs::perms::others_exec);
    tu::write_text_file(server_dir_ / "brief.txt", "vom Server");
    Synchronize::start();
  }

  void TearDown() override
  {
    remove_account();
    SshKeyFileTest::TearDown();
  }

  static void remove_account()
  {
    const auto accounts = Config::instance().ssh_accounts_snapshot();
    for (std::size_t i = accounts.size(); i-- > 0;)
      if (accounts[i].name() == KEY_ACCOUNT)
        Config::instance().remove_ssh_account(i);
  }

  std::wstring on_server() const
  {
    return util::string_to_wstring(KEY_ACCOUNT + ":" + server_dir_.string());
  }

  std::vector<SshDirEntry> listed_with(const fs::path &key_file,
                                       const std::string &password,
                                       SyncReport &report) const
  {
    Config::instance().add(account_of(KEY_ACCOUNT, key_file, password));
    SyncReportGuard guard(&report);
    return ssh_list_dir(on_server());
  }
};

} // namespace

TEST_F(
    SshKeyFileTest,
    AKeyFileThatCannotBeUsedSaysWhatIsWrongWithIt) // [SshLoginTests.md#AKeyFileThatCannotBeUsedSaysWhatIsWrongWithIt]
{
  std::ofstream(root_ / "id_plain.pub") << plain_line_ << "\n";
  std::ofstream(root_ / "schluessel.ppk")
      << "PuTTY-User-Key-File-3: ssh-ed25519\nEncryption: none\n";
  std::ofstream(root_ / "brief.txt") << "Liebe Anna,\n";

  EXPECT_EQ(refusal(root_ / "fehlt"), "ssh_key_file_missing");
  EXPECT_EQ(refusal(root_ / "id_plain.pub"), "ssh_key_file_public")
      << "the two halves lie side by side, and this is the one picked by "
         "mistake";
  EXPECT_EQ(refusal(root_ / "schluessel.ppk"), "ssh_key_file_putty");
  EXPECT_EQ(refusal(root_ / "brief.txt"), "ssh_key_file_unknown");
  EXPECT_EQ(refusal(locked_key_), "ssh_key_passphrase_wrong")
      << "a key with a passphrase does not open without it";
  EXPECT_EQ(refusal(locked_key_, "falsch"), "ssh_key_passphrase_wrong");
  EXPECT_EQ(refusal(locked_key_, PASSPHRASE), std::nullopt);
  EXPECT_EQ(refusal(plain_key_), std::nullopt);
  EXPECT_EQ(refusal(plain_key_, "ueberfluessig"), std::nullopt)
      << "a key without a passphrase does not mind one";
  EXPECT_EQ(refusal({}), std::nullopt)
      << "an account without a key file logs in with its password";
}

TEST_F(
    SshLoginTest,
    AnAccountWithAKeyFileLogsInWithoutAPassword) // [SshLoginTests.md#AnAccountWithAKeyFileLogsInWithoutAPassword]
{
  const AuthorizedKeys authorized(plain_line_ + "\n");
  SyncReport report;

  const std::vector<SshDirEntry> entries = listed_with(plain_key_, "", report);

  ASSERT_EQ(entries.size(), 1u)
      << (report.errors().empty() ? L"" : report.errors().front());
  EXPECT_EQ(entries.front().name, L"brief.txt");
  EXPECT_TRUE(report.errors().empty());
}

TEST_F(
    SshLoginTest,
    AKeyWithAPassphraseLogsInWithThePasswordOfTheAccount) // [SshLoginTests.md#AKeyWithAPassphraseLogsInWithThePasswordOfTheAccount]
{
  const AuthorizedKeys authorized(locked_line_ + "\n");
  SyncReport report;

  const std::vector<SshDirEntry> entries =
      listed_with(locked_key_, PASSPHRASE, report);

  EXPECT_EQ(entries.size(), 1u)
      << (report.errors().empty() ? L"" : report.errors().front());
  EXPECT_TRUE(report.errors().empty());
}

TEST_F(
    SshLoginTest,
    ASynchronisationRunsThroughAnAccountWithAKeyFile) // [SshLoginTests.md#ASynchronisationRunsThroughAnAccountWithAKeyFile]
{
  const AuthorizedKeys authorized(plain_line_ + "\n");
  Config::instance().add(account_of(KEY_ACCOUNT, plain_key_, ""));
  SyncItem si;
  si.sync_cycle(0);
  si.sync_item_type(SyncItemType::Dir);
  si.source(on_server());
  si.target(local_dir_.wstring());
  SyncReport report;
  std::size_t copies = 0;
  {
    SyncReportGuard guard(&report);
    copies = tu::run_sync(si);
  }

  EXPECT_EQ(copies, 1u) << (report.errors().empty() ? L""
                                                    : report.errors().front());
  EXPECT_EQ(tu::read_text_file(local_dir_ / "brief.txt"), "vom Server");
  EXPECT_TRUE(report.successful());
}

TEST_F(
    SshLoginTest,
    AKeyTheServerDoesNotKnowIsARefusedLoginAndThePasswordIsNotSentInstead) // [SshLoginTests.md#AKeyTheServerDoesNotKnowIsARefusedLoginAndThePasswordIsNotSentInstead]
{
  SyncReport report;

  const std::vector<SshDirEntry> entries =
      listed_with(plain_key_, SSH_PASSWORD, report);

  EXPECT_TRUE(entries.empty()) << "with a key file the password field is a "
                                  "passphrase and must not log in";
  ASSERT_EQ(report.errors().size(), 1u);
  EXPECT_NE(report.errors().front().find(fsu::make_error_message(
                fsu::FileInfoResult::AuthenticationFailed)),
            std::wstring::npos)
      << report.errors().front();
  EXPECT_TRUE(report.abandoned());
}
#endif

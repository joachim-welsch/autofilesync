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
#include "TestPaths.h"
#include "FileUtil.h"
#include "SshTest.h"
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
import afs_core.ssh_host_key_verification;
import afs_core.item_status;
import afs_core.encryption_key;
import afs_core.config;
import afs_core.synchronize;
import utilities.logging;
import utilities.recycle_bin;

namespace fs = std::filesystem;

namespace {

constexpr const char *PRIVATE_TEMP_DIR_VARIABLE =
    "AFS_TEST_TEMP_DIR"; // [TestMain.md#private-temp-dir]

using Snapshot = std::set<std::string>;

Snapshot snapshot_of(const fs::path &dir)
{
  Snapshot entries;
  std::error_code ec;
  for (auto it = fs::recursive_directory_iterator(
           dir, fs::directory_options::skip_permission_denied, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
    entries.insert(it->path().string());
  return entries;
}

std::string difference(const Snapshot &from, const Snapshot &to,
                       const std::string &label)
{
  std::string text;
  for (const std::string &entry : to)
    if (!from.contains(entry))
      text += "\n  " + label + " " + entry;
  return text;
}

std::vector<std::string> leaks; // [TestMain.md#leaks-fail-in-the-environment]

class LeftoverListener
    : public ::testing::
          EmptyTestEventListener { // [TestMain.md#LeftoverListener]
  fs::path watched_;
  Snapshot before_;

public:
  explicit LeftoverListener(fs::path watched) : watched_(std::move(watched)) {}
  void OnTestStart(const ::testing::TestInfo &) override
  {
    before_ = snapshot_of(watched_);
  }
  void OnTestEnd(const ::testing::TestInfo &test) override
  {
    const Snapshot after = snapshot_of(watched_);
    const std::string changes = difference(before_, after, "left behind:") +
                                difference(after, before_, "removed:");
    if (!changes.empty())
      leaks.push_back(std::string(test.test_suite_name()) + "." + test.name() +
                      changes);
  }
};

struct GlobalState { // [TestMain.md#GlobalStateListener]
  std::size_t items = 0;
  std::size_t accounts = 0;
  std::size_t devices = 0;
  std::wstring config_file;
  std::string recipient;
  fs::path bin;
  std::wstring log;
  bool pass_alive = false;
  fs::path working_dir;
  bool operator==(const GlobalState &) const = default;
};

GlobalState global_state()
{
  const AFS_Core::Config &config = AFS_Core::Config::instance();
  std::error_code ec;
  return {config.syncitems().size(),
          config.ssh_accounts_snapshot().size(),
          config.devices_snapshot().size(),
          config.pathname(),
          config.settings().encryption_recipient(),
          Utilities::RecycleBin::instance().bin_path(),
          Utilities::Logging::instance().get_log_file_path_name(),
          AFS_Core::Synchronize::has_instance(),
          fs::current_path(ec)};
}

std::string changes(const GlobalState &before, const GlobalState &after)
{
  std::string text;
  const auto note = [&](bool same, const char *what) {
    text += same ? "" : std::string("\n  changed: ") + what;
  };
  note(before.items == after.items, "sync items in Config");
  note(before.accounts == after.accounts, "accounts in Config");
  note(before.devices == after.devices, "devices in Config");
  note(before.config_file == after.config_file, "file name of Config");
  note(before.recipient == after.recipient, "encryption recipient in Config");
  note(before.bin == after.bin, "path of the recycle bin");
  note(before.log == after.log, "log file");
  note(before.pass_alive == after.pass_alive, "Synchronize instance");
  note(before.working_dir == after.working_dir, "working directory");
  return text;
}

class GlobalStateListener
    : public ::testing::
          EmptyTestEventListener { // [TestMain.md#GlobalStateListener]
  GlobalState before_;

public:
  void OnTestStart(const ::testing::TestInfo &) override
  {
    before_ = global_state();
  }
  void OnTestEnd(const ::testing::TestInfo &test) override
  {
    const std::string changed = changes(before_, global_state());
    if (!changed.empty())
      leaks.push_back(std::string(test.test_suite_name()) + "." + test.name() +
                      changed);
  }
};

#ifndef _WIN32
void remove_entries_of_the_ssh_user(
    const fs::path &dir) // [TestMain.md#entries-of-the-ssh-user]
{
  std::vector<fs::path> foreign;
  std::error_code ec;
  for (auto it = fs::recursive_directory_iterator(
           dir, fs::directory_options::skip_permission_denied, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    struct stat entry{};
    if (lstat(it->path().c_str(), &entry) != 0 || entry.st_uid == getuid())
      continue;
    foreign.push_back(it->path());
    it.disable_recursion_pending();
  }
  for (const fs::path &path : foreign)
    SSHTest::remove_remote_tree(path.string());
}
#endif

void remove_arbiter_locks() // [TestMain.md#arbiter-locks]
{
  std::error_code ec;
  for (const fs::directory_entry &entry :
       fs::directory_iterator(fs::temp_directory_path(), ec))
    if (entry.path().extension() == ".lock" &&
        entry.path().filename().string().starts_with("autofilesync-"))
      fs::remove(entry.path(), ec);
}

class ScratchDirCleaner
    : public ::testing::
          EmptyTestEventListener { // [TestMain.md#ScratchDirCleaner]
public:
  void OnTestEnd(const ::testing::TestInfo &) override
  {
#ifndef _WIN32
    if (std::getenv(PRIVATE_TEMP_DIR_VARIABLE) != nullptr)
      remove_entries_of_the_ssh_user(fs::temp_directory_path());
#endif
    std::error_code ec;
    fs::remove_all(TestPaths::scratch_dir(), ec);
    fs::remove_all(fs::path(tu::test_source_dir()).parent_path(), ec);
    fs::remove_all(AFS_Core::item_status::directory(),
                   ec); // [TestMain.md#item-status]
    fs::remove(AFS_Core::encryption_key::identity_file(), ec);
    remove_arbiter_locks();
  }
};

class ScratchLogEnvironment
    : public ::testing::Environment { // [TestMain.md#ScratchLogEnvironment]
  fs::path log_path_;

public:
  explicit ScratchLogEnvironment(fs::path log_path)
      : log_path_(std::move(log_path))
  {
  }
  void SetUp() override
  {
    Utilities::Logging::instance().set_log_file_path_name(log_path_.wstring());
  }
  void TearDown() override
  {
    Utilities::Logging::shutdown();
    fs::remove(log_path_);
    for (const std::string &leak : leaks)
      ADD_FAILURE() << "test did not leave things as it found them: " << leak;
  }
};

int run_tests(int argc, char *argv[])
{
  ::testing::InitGoogleTest(&argc, argv);
  AFS_Core::on_unknown_host_key([](const std::string &, const std::string &) {
    return true;
  }); // [TestMain.md#unknown-host-keys]
  const fs::path temp_dir = fs::temp_directory_path();
  ::testing::AddGlobalTestEnvironment(new ScratchLogEnvironment(
      temp_dir / "autofilesync_integrationtests.log"));
  ::testing::TestEventListeners &listeners =
      ::testing::UnitTest::GetInstance()->listeners();
  if (std::getenv(PRIVATE_TEMP_DIR_VARIABLE) != nullptr)
    listeners.Append(new LeftoverListener(temp_dir));
  listeners.Append(new GlobalStateListener);
  listeners.Append(new ScratchDirCleaner); // [TestMain.md#listener-order]
  return RUN_ALL_TESTS();
}

#ifdef _WIN32
std::wstring variable(const wchar_t *name)
{
  const wchar_t *value = _wgetenv(name);
  return value != nullptr ? value : L"";
}

void use_private_home(const fs::path &home) // [TestMain.md#private-home]
{
  const fs::path real_home = variable(L"USERPROFILE");
  const fs::path real_config = variable(L"APPDATA");
  std::error_code ec;
  fs::create_directories(home / ".ssh");
  fs::create_directories(home / "AppData" / "Roaming");
  fs::create_directories(home / "AppData" / "Local");
  fs::copy_file(real_home / ".ssh" / "known_hosts",
                home / ".ssh" / "known_hosts", ec);
  _putenv_s(TestPaths::USER_CONFIG_DIR_VARIABLE,
            (real_config / "autofilesync")
                .string()
                .c_str()); // [TestMain.md#config-of-the-user]
  _wputenv_s(
      L"PYTHONUSERBASE",
      (real_config / "Python").c_str()); // [TestMain.md#python-of-the-user]
  _wputenv_s(L"USERPROFILE", home.c_str());
  _wputenv_s(L"APPDATA", (home / "AppData" / "Roaming").c_str());
  _wputenv_s(L"LOCALAPPDATA", (home / "AppData" / "Local").c_str());
}

void open_for_the_ssh_user(
    const fs::path &dir) // [TestMain.md#ssh-user-writes-here]
{
  const std::wstring grant = L"icacls \"" + dir.wstring() +
                             L"\" /grant *S-1-1-0:(OI)(CI)F /Q >NUL 2>&1";
  _wsystem(grant.c_str());
}

HANDLE job_ending_with_this_process() // [TestMain.md#job]
{
  const HANDLE job = CreateJobObjectW(nullptr, nullptr);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (job != nullptr)
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits,
                            sizeof(limits));
  return job;
}

int run_again()
{
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION child{};
  std::wstring command_line = GetCommandLineW();
  const HANDLE job = job_ending_with_this_process();
  if (!CreateProcessW(nullptr, command_line.data(), nullptr, nullptr, TRUE,
                      CREATE_SUSPENDED, nullptr, nullptr, &startup, &child))
    return 1;
  AssignProcessToJobObject(job, child.hProcess);
  ResumeThread(child.hThread);
  WaitForSingleObject(child.hProcess, INFINITE);
  DWORD exit_code = 1;
  GetExitCodeProcess(child.hProcess, &exit_code);
  CloseHandle(child.hThread);
  CloseHandle(child.hProcess);
  CloseHandle(job);
  return static_cast<int>(exit_code);
}

int run_in_private_temp_dir() // [TestMain.md#private-temp-dir]
{
  const fs::path temp_dir =
      fs::temp_directory_path() /
      ("afs" +
       std::to_string(GetCurrentProcessId())); // [TestMain.md#short-name]
  fs::create_directories(temp_dir);
  open_for_the_ssh_user(temp_dir);
  use_private_home(temp_dir / "home");
  _wputenv_s(L"TMP", temp_dir.c_str());
  _wputenv_s(L"TEMP", temp_dir.c_str());
  _putenv_s(PRIVATE_TEMP_DIR_VARIABLE, temp_dir.string().c_str());
  const int exit_code = run_again();
  std::error_code ec;
  fs::remove_all(temp_dir, ec);
  return exit_code;
}
#else
fs::path config_dir_of_the_user(
    const fs::path &real_home) // [TestMain.md#config-of-the-user]
{
#ifdef _MACOS
  return real_home / "Library" / "Application Support" / "autofilesync";
#else
  const char *xdg_config = std::getenv("XDG_CONFIG_HOME");
  return (xdg_config != nullptr && *xdg_config != 0 ? fs::path(xdg_config)
                                                    : real_home / ".config") /
         "autofilesync";
#endif
}

void use_private_home(const fs::path &home) // [TestMain.md#private-home]
{
  const char *real_home = std::getenv("HOME");
  std::error_code ec;
  fs::create_directories(home / ".ssh");
  if (real_home != nullptr) {
    fs::copy_file(fs::path(real_home) / ".ssh" / "known_hosts",
                  home / ".ssh" / "known_hosts", ec);
    setenv(TestPaths::USER_CONFIG_DIR_VARIABLE,
           config_dir_of_the_user(real_home).c_str(),
           1); // [TestMain.md#config-of-the-user]
  }
  setenv("HOME", home.c_str(), 1);
  unsetenv("XDG_CONFIG_HOME");
  unsetenv("XDG_CACHE_HOME");
}

fs::path
dir_the_ssh_user_can_reach() // [TestMain.md#dir-the-ssh-user-can-reach]
{
  const fs::path temp_dir = fs::temp_directory_path();
  struct stat info{};
  if (stat(temp_dir.c_str(), &info) == 0 && (info.st_mode & S_IXOTH) != 0)
    return temp_dir;
  return "/tmp";
}

int run_in_private_temp_dir(char *argv[]) // [TestMain.md#private-temp-dir]
{
  const fs::path temp_dir =
      dir_the_ssh_user_can_reach() /
      ("autofilesync_integrationtests_" + std::to_string(getpid()));
  fs::create_directories(temp_dir);
  fs::permissions(temp_dir,
                  fs::perms::all); // [TestMain.md#ssh-user-writes-here]
  use_private_home(temp_dir / "home");
  setenv("TMPDIR", temp_dir.c_str(), 1);
  setenv(PRIVATE_TEMP_DIR_VARIABLE, temp_dir.c_str(), 1);
  const pid_t child = fork();
  if (child == 0) {
    execvp(argv[0], argv);
    _exit(127);
  }
  int status = 0;
  waitpid(child, &status, 0);
  std::error_code ec;
  fs::remove_all(temp_dir, ec);
  return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
#endif

} // namespace

int main(int argc, char *argv[])
{
#ifdef _WIN32
  if (std::getenv(PRIVATE_TEMP_DIR_VARIABLE) == nullptr &&
      !IsDebuggerPresent()) // [TestMain.md#debugger]
    return run_in_private_temp_dir();
#else
  if (std::getenv(PRIVATE_TEMP_DIR_VARIABLE) == nullptr)
    return run_in_private_temp_dir(argv);
#endif
  return run_tests(argc, argv);
}

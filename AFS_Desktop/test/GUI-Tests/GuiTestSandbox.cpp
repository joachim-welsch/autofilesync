/*
 * Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of AFS_Desktop, the desktop program of AutoFileSync.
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
#include "GuiTestSandbox.h"
#include <wx/config.h>
#include <wx/fileconf.h>
#include <cstdlib>
#include <fstream>
#include <string>
#ifdef _WIN32
#include <process.h>
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif
import afs_core.sync_arbiter;
import afs_core.device_link;
using namespace AFS_Core;

namespace fs = std::filesystem;

namespace guitest {
namespace {

fs::path sandbox_root;
fs::path home_before_redirection;

fs::path home_in_environment()
{
#ifdef _WIN32
  const wchar_t *home = _wgetenv(L"USERPROFILE");
#else
  const char *home = std::getenv("HOME");
#endif
  return home != nullptr ? fs::path(home) : fs::path();
}

#ifdef _WIN32
void set_environment_variable(
    const wchar_t *name,
    const fs::path &value) // [GuiTestSandbox.md#set_environment_variable]
{
  _wputenv_s(name, value.c_str());
  SetEnvironmentVariableW(name, value.c_str());
}
#else
void set_environment_variable(const char *name, const fs::path &value)
{
  setenv(name, value.c_str(), 1);
}
#endif

int current_process_id()
{
#ifdef _WIN32
  return _getpid();
#else
  return getpid();
#endif
}

void redirect_user_directories()
{
#ifdef _WIN32
  fs::create_directories(GuiTestSandbox::root() / "tmp");
  set_environment_variable(L"TMP",
                           GuiTestSandbox::root() /
                               "tmp"); // [GuiTestSandbox.md#temp-and-local]
  set_environment_variable(L"TEMP", GuiTestSandbox::root() / "tmp");
  set_environment_variable(L"LOCALAPPDATA", GuiTestSandbox::root() / "Local");
  set_environment_variable(
      L"APPDATA", GuiTestSandbox::root() /
                      "AppData"); // [GuiTestSandbox.md#which-variables-matter]
  set_environment_variable(L"USERPROFILE", GuiTestSandbox::root());
  set_environment_variable(L"HOME", GuiTestSandbox::root());
  set_environment_variable(
      L"HOMEDRIVE", GuiTestSandbox::root()
                        .root_name()); // [GuiTestSandbox.md#homedrive-homepath]
  set_environment_variable(
      L"HOMEPATH",
      GuiTestSandbox::root().relative_path().wstring().insert(0, L"\\"));
  for (const wchar_t *one_drive :
       {L"OneDrive", L"OneDriveConsumer",
        L"OneDriveCommercial"}) // [GuiTestSandbox.md#no-real-cloud-folders]
    set_environment_variable(one_drive, fs::path());
#else
  set_environment_variable("HOME", GuiTestSandbox::root());
  set_environment_variable("XDG_CONFIG_HOME",
                           GuiTestSandbox::root() / ".config");
#endif
}

void isolate_input_method() // [GuiTestSandbox.md#isolate_input_method]
{
#ifdef __linux__
  setenv("GTK_IM_MODULE", "gtk-im-context-simple", 1);
#endif
}

void write_file(const fs::path &pathname, const std::string &content)
{
  fs::create_directories(pathname.parent_path());
  std::ofstream(pathname) << content;
}

std::string minimal_config() // [GuiTestSandbox.md#minimal_config]
{
  return std::string("{\n") +
         "  \"Settings\": {\"StartMinimzed\": \"false\", "
         "\"MinimizeInsteadOfClose\": \"false\","
         " \"Autostart\": \"false\", \"StartSyncAtStart\": \"false\","
         " \"ShowErrors\": \"false\", \"ShowWarnings\": \"false\", "
         "\"ShowInfos\": \"false\"},\n" +
         "  \"Logging\": {\"LogLevel\": \"Error\", \"LogFilePathName\": \"" +
         (sandbox_root / "autofilesync.log").generic_string() +
         "\", \"RetentionDays\": \"1\", \"EditorPathName\": \"true\"}\n}\n";
}

fs::path new_sandbox_dir()
{
  const fs::path dir =
      fs::temp_directory_path() /
      ("autofilesync-guitest-" + std::to_string(current_process_id()));
  std::error_code ignored;
  fs::remove_all(dir, ignored);
  fs::create_directories(dir);
  return dir;
}

#ifdef _WIN32
constexpr wchar_t SANDBOX_VARIABLE[] =
    L"AFS_GUITEST_SANDBOX"; // [GuiTestSandbox.md#own-process]

std::optional<fs::path> sandbox_of_the_starter()
{
  const wchar_t *dir = _wgetenv(SANDBOX_VARIABLE);
  return dir != nullptr && *dir != 0 ? std::optional<fs::path>(dir)
                                     : std::nullopt;
}

bool debugger_attached() { return IsDebuggerPresent() != 0; }

HANDLE job_ending_with_this_process() // [GuiTestSandbox.md#job]
{
  const HANDLE job = CreateJobObjectW(nullptr, nullptr);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (job != nullptr)
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits,
                            sizeof(limits));
  return job;
}

int run_again(char **)
{
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION child{};
  std::wstring command_line = GetCommandLineW();
  const HANDLE job = job_ending_with_this_process();
  if (!CreateProcessW(nullptr, command_line.data(), nullptr, nullptr, TRUE,
                      CREATE_SUSPENDED, nullptr, nullptr, &startup, &child))
    return EXIT_FAILURE;
  AssignProcessToJobObject(job, child.hProcess);
  ResumeThread(child.hThread);
  WaitForSingleObject(child.hProcess, INFINITE);
  DWORD exit_code = EXIT_FAILURE;
  GetExitCodeProcess(child.hProcess, &exit_code);
  CloseHandle(child.hThread);
  CloseHandle(child.hProcess);
  CloseHandle(job);
  return static_cast<int>(exit_code);
}
#else
constexpr char SANDBOX_VARIABLE[] =
    "AFS_GUITEST_SANDBOX"; // [GuiTestSandbox.md#own-process]

std::optional<fs::path> sandbox_of_the_starter()
{
  const char *dir = std::getenv(SANDBOX_VARIABLE);
  return dir != nullptr && *dir != 0 ? std::optional<fs::path>(dir)
                                     : std::nullopt;
}

bool debugger_attached() { return false; }

int run_again(char **argv)
{
  const pid_t child = fork();
  if (child == 0) {
    execvp(argv[0], argv);
    _exit(127);
  }
  int status = 0;
  waitpid(child, &status, 0);
  return WIFEXITED(status) ? WEXITSTATUS(status) : EXIT_FAILURE;
}
#endif

} // namespace

std::optional<int> GuiTestSandbox::run_in_own_process(
    char **argv) // [GuiTestSandbox.md#own-process]
{
  if (sandbox_of_the_starter() || debugger_attached())
    return std::nullopt;
  const fs::path dir = new_sandbox_dir();
  set_environment_variable(SANDBOX_VARIABLE, dir);
  const int exit_code = run_again(argv);
  std::error_code ignored;
  fs::remove_all(dir, ignored);
  return exit_code;
}

void GuiTestSandbox::create()
{
  const std::optional<fs::path> given = sandbox_of_the_starter();
  sandbox_root = given ? *given : new_sandbox_dir();
  home_before_redirection = home_in_environment();
  redirect_user_directories();
  isolate_input_method();
  AFS_Core::SyncArbiter::
      use_private_scope(); // [GuiTestSandbox.md#use_private_scope]
  AFS_Core::DeviceLink::
      use_private_scope(); // same reason: the device link must not take the user program's role
  write_file(config_file(), minimal_config());
  reset_source_and_target();
}

void GuiTestSandbox::
    reset_source_and_target() // [GuiTestSandbox.md#reset_source_and_target]
{
  std::error_code ignored;
  fs::remove_all(source_dir(), ignored);
  fs::remove_all(target_dir(), ignored);
  write_file(source_dir() / "beispiel.txt", "Inhalt der Quelldatei\n");
  fs::create_directories(target_dir());
}

void GuiTestSandbox::
    isolate_preferences() // [GuiTestSandbox.md#isolate_preferences]
{
  wxConfigBase::Set(new wxFileConfig(wxEmptyString, wxEmptyString,
                                     (sandbox_root / "GuiTests.ini").string(),
                                     wxEmptyString, wxCONFIG_USE_LOCAL_FILE));
}

void GuiTestSandbox::remove()
{
  std::error_code ignored;
  if (!sandbox_of_the_starter())
    fs::remove_all(sandbox_root, ignored);
}

const fs::path &GuiTestSandbox::root() { return sandbox_root; }

const fs::path &
GuiTestSandbox::developer_home() // [GuiTestSandbox.md#developer_home]
{
  return home_before_redirection;
}

fs::path GuiTestSandbox::config_file()
{
#ifdef _WIN32
  return sandbox_root / "AppData" / "autofilesync" / "autofilesync.json";
#elif defined(_MACOS)
  return sandbox_root / "Library" / "Application Support" / "autofilesync" /
         "autofilesync.json"; // [GuiTestSandbox.md#config_file]
#else
  return sandbox_root / ".config" / "autofilesync" / "autofilesync.json";
#endif
}

fs::path GuiTestSandbox::source_dir() { return sandbox_root / "quelle"; }

fs::path GuiTestSandbox::target_dir() { return sandbox_root / "ziel"; }

} // namespace guitest

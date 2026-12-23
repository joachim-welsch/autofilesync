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
#include <optional>
#include <stop_token>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
module afs_core.restore_tree;
import afs_core.check_path;
import afs_core.encryption_key;
import afs_core.sftp_connection;
import afs_core.sync_base;
import afs_core.sync_file_ssh;
import afs_core.sync_item;
import afs_core.synchronize;
import afs_core.target_encryption;
import utilities.str_util;
import utilities.translation;

namespace AFS_Core {

namespace restore_tree {

namespace fs = std::filesystem;
using std::wstring;
using translation::translate;

namespace {
constexpr wchar_t RESTORING_SUFFIX[] =
    L".afs-restoring"; // [RestoreTree.md#restoring-suffix]

struct Entry {
  wstring name;
  bool directory = false;
  bool file = false;
};

class Walk { // [RestoreTree.md#Walk]
  const wstring root_;
  const fs::path destination_;
  const bool remote_;
  const bool with_versions_;
  std::stop_token stop_;
  const Progress &progress_;
  TreeRestoreResult result_;

  wstring source_of(const wstring &relative) const
  {
    return root_ +
           (remote_ ? relative : fs::path(relative).make_preferred().wstring());
  }
  std::vector<Entry> remote_entries(const wstring &directory) const
  {
    std::vector<Entry> entries;
    for (const SshDirEntry &entry : ssh_list_dir(directory))
      entries.push_back({entry.name, entry.is_directory && !entry.is_symlink,
                         entry.is_regular_file});
    return entries;
  }
  std::vector<Entry> local_entries(const wstring &directory) const
  {
    std::vector<Entry> entries;
    std::error_code ec;
    for (fs::directory_iterator
             it(directory, fs::directory_options::skip_permission_denied, ec),
         end;
         !ec && it != end; it.increment(ec))
      entries.push_back({it->path().filename().wstring(),
                         it->is_directory(ec) && !it->is_symlink(ec),
                         it->is_regular_file(ec) && !it->is_symlink(ec)});
    return entries;
  }
  void failed(const wstring &relative,
              const wstring &reason) // [RestoreTree.md#failures]
  {
    ++result_.failed;
    if (result_.failures.size() < MAX_FAILURES_LISTED)
      result_.failures.push_back(relative + L": " + reason);
    log_error(reason, source_of(relative));
  }
  bool left_out(const Entry &entry,
                const fs::path &target) // [RestoreTree.md#left-out]
  {
    std::error_code ec;
    if (entry.name.ends_with(RESTORING_SUFFIX) ||
        entry.name.ends_with(PART_SUFFIX))
      return true;
    if (!with_versions_ && father_son_backup(entry.name))
      return ++result_.versions_left > 0;
    return fs::exists(fs::symlink_status(target, ec)) && ++result_.existing > 0;
  }
  std::optional<fs::path>
  fetched(const wstring &relative) // [RestoreTree.md#fetched]
  {
    if (!remote_)
      return fs::path(source_of(relative));
    const fs::path scratch = target_encryption::scratch_file();
    const CopyResult copied =
        copy_ssh_to_fs(source_of(relative), scratch.wstring());
    if (copied == CopyResult::OK)
      return scratch;
    std::error_code ec;
    fs::remove(scratch, ec);
    if (copied == CopyResult::Error)
      failed(relative, translate("restore_tree_download_failed"));
    return std::nullopt;
  }
  bool put_plain(const fs::path &local, const fs::path &part)
  {
    std::error_code ec;
    fs::copy_file(local, part, fs::copy_options::overwrite_existing, ec);
    return !ec;
  }
  bool put_in_place(const fs::path &local, const fs::path &part,
                    const fs::path &target)
  {
    std::error_code ec;
    fs::last_write_time(part, fs::last_write_time(local, ec),
                        ec); // [RestoreTree.md#time]
    fs::rename(part, target, ec);
    return !ec;
  }
  void restore_file(const wstring &relative,
                    const fs::path &target) // [RestoreTree.md#restore_file]
  {
    const std::optional<fs::path> local = fetched(relative);
    if (!local)
      return;
    const fs::path part = target.wstring() + RESTORING_SUFFIX;
    const age::Result opened = target_encryption::decrypt_file(*local, part);
    const bool readable =
        opened == age::Result::OK ||
        (opened == age::Result::NotEncrypted && put_plain(*local, part));
    if (readable && put_in_place(*local, part, target))
      ++(opened == age::Result::OK ? result_.decrypted : result_.copied);
    else
      failed(relative, target_encryption::message(
                           readable || opened == age::Result::NotEncrypted
                               ? age::Result::WriteFailed
                               : opened));
    std::error_code ec;
    fs::remove(part, ec);
    if (remote_)
      fs::remove(*local, ec);
  }
  void restore_entry(const wstring &relative, const Entry &entry,
                     std::vector<wstring> &pending)
  {
    const wstring below = relative + entry.name;
    const fs::path target = destination_ / fs::path(below);
    if (entry.directory)
      pending.push_back(below + L'/');
    if (!entry.file || left_out(entry, target))
      return;
    if (progress_)
      progress_(below);
    restore_file(below, target);
  }
  void restore_directory(const wstring &relative, std::vector<wstring> &pending)
  {
    std::error_code ec;
    fs::create_directories(destination_ / fs::path(relative), ec);
    if (ec)
      return failed(relative, util::string_to_wstring(ec.message()));
    const std::vector<Entry> entries = remote_
                                           ? remote_entries(source_of(relative))
                                           : local_entries(source_of(relative));
    if (entries.empty() && remote_ &&
        !ssh_is_directory(source_of(relative))) // [RestoreTree.md#unlistable]
      return failed(relative, translate("restore_tree_download_failed"));
    for (const Entry &entry : entries) {
      if (stop_.stop_requested())
        return;
      restore_entry(relative, entry, pending);
    }
  }

public:
  Walk(wstring root, fs::path destination, bool remote, bool with_versions,
       std::stop_token stop, const Progress &progress)
      : root_(std::move(root)), destination_(std::move(destination)),
        remote_(remote), with_versions_(with_versions), stop_(std::move(stop)),
        progress_(progress)
  {
  }
  TreeRestoreResult operator()()
  {
    std::vector<wstring> pending{wstring()};
    while (!pending.empty() && !stop_.stop_requested()) {
      const wstring relative = std::move(pending.back());
      pending.pop_back();
      restore_directory(relative, pending);
    }
    result_.stopped = stop_.stop_requested();
    return std::move(result_);
  }
};

bool within(const fs::path &inner, const fs::path &outer)
{
  const fs::path relative =
      inner.lexically_normal().lexically_relative(outer.lexically_normal());
  return !relative.empty() && *relative.begin() != "..";
}

std::optional<wstring> refusal(const wstring &encrypted_dir,
                               const fs::path &destination,
                               bool remote) // [RestoreTree.md#refusal]
{
  std::error_code ec;
  if (encryption_key::identities().empty())
    return translate("encryption_key_secret_missing");
  if (encrypted_dir.empty() || destination.empty() ||
      !(remote ? ssh_is_directory(encrypted_dir)
               : fs::is_directory(encrypted_dir, ec)))
    return translate("restore_tree_no_source");
  if (!remote && (within(destination, fs::path(encrypted_dir)) ||
                  within(fs::path(encrypted_dir), destination)))
    return translate("restore_tree_folders_overlap");
  return std::nullopt;
}
} // namespace

TreeRestoreResult run(const wstring &encrypted_dir, const fs::path &destination,
                      bool with_versions, std::stop_token stop,
                      const Progress &progress) // [RestoreTree.md#run]
{
  const bool remote = get_account_from_path(encrypted_dir).has_value();
  const Synchronize::StopScope own_stop(stop); // [Synchronize.md#StopScope]
  [[maybe_unused]] const SshSessionScope ssh_sessions;
  const wstring source =
      remote ? encrypted_dir : without_volume_spec(encrypted_dir);
  if (const std::optional<wstring> refused =
          refusal(source, destination, remote)) {
    TreeRestoreResult result;
    result.refusal = *refused;
    return result;
  }
  return Walk(util::with_trailing_char(
                  source, remote ? L'/' : fs::path::preferred_separator),
              destination, remote, with_versions, stop, progress)();
}

} // namespace restore_tree

} // namespace AFS_Core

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
#include <filesystem>
#include <UtilitiesConfig.h>
#include <optional>
#include <set>
#include <vector>
#include <cstdint>
#include <string>
#include <mutex>
#include <chrono>
#include <map>
#include <memory>
#include <utility>
#include <fstream>
#include <system_error>
#include <string_view>
module afs_core.sync_tree;
import afs_core.sync_file_ssh;
import afs_core.synchronize;
import afs_core.copy_log;
import afs_core.global;
import utilities.str_util;
import utilities.logging;
import utilities.translation;

namespace AFS_Core {

using std::wstring;
using namespace util;
namespace fs = std::filesystem;

namespace {
wstring root_path(const wstring &path, bool ssh)
{
  return ssh ? path : without_volume_spec(path);
}

bool source_present(SyncTree::DirState state)
{
  return state != SyncTree::DirState::NewInTarget &&
         state != SyncTree::DirState::DeletedInSource;
}

bool target_present(SyncTree::DirState state)
{
  return state != SyncTree::DirState::NewInSource &&
         state != SyncTree::DirState::DeletedInTarget;
}
} // namespace

SyncTree::SyncTree(const SyncItem &si, std::size_t &copy_count, bool only_count,
                   SyncState *state)
    : SyncBase(si, copy_count, only_count, state)
{
}

wchar_t SyncTree::source_separator()
    const // SSH/SFTP paths always use '/', regardless of the client platform
{
  return sync_item_.ssh_source() ? L'/' : DIR_SEPARATOR;
}

wchar_t SyncTree::target_separator() const
{
  return sync_item_.ssh_target() ? L'/' : DIR_SEPARATOR;
}

bool SyncTree::junction_as_link(
    const fs::path &path) const // [SyncTree.md#junctions]
{
  if (!symlink_util::junction(path))
    return false;
  return sync_item_.symlink_mode() != SymlinkMode::FileContent ||
         symlink_util::system_link(path);
}

std::vector<SyncTree::Entry>
SyncTree::list_source(const wstring &sourcename) const
{
  std::vector<Entry> entries;
  if (sync_item_.ssh_source()) {
    for (const SshDirEntry &entry : ssh_list_dir(sourcename))
      entries.push_back({entry.name, entry.is_directory, entry.is_regular_file,
                         entry.is_symlink});
    return entries;
  }
  for (const fs::directory_entry &entry :
       fs::directory_iterator(with_trailing_char(sourcename, DIR_SEPARATOR))) {
    std::error_code ec; // [SyncTree.md#list_source]
    entries.push_back(
        {entry.path().filename().wstring(), entry.is_directory(ec),
         entry.is_regular_file(ec),
         entry.is_symlink(ec) ||
             (entry.is_directory(ec) && junction_as_link(entry.path()))});
  }
  return entries;
}

SyncTree::Names SyncTree::list_target_dirs(
    const wstring &targetname) const // [SyncTree.md#target-only-directories]
{
  Names dirs;
  if (sync_item_.ssh_target()) {
    for (const SshDirEntry &entry : ssh_list_dir(targetname))
      if (entry.is_directory && !entry.is_symlink)
        dirs.insert(entry.name);
    return dirs;
  }
  std::error_code not_listed, ec;
  for (const fs::directory_entry &entry :
       fs::directory_iterator(targetname, not_listed))
    if (entry.is_directory(ec) && !entry.is_symlink(ec))
      dirs.insert(entry.path().filename().wstring());
  if (not_listed &&
      not_listed !=
          std::errc::
              no_such_file_or_directory) // [SyncTree.md#target-only-directories]
    throw fs::filesystem_error("target directory cannot be listed", targetname,
                               not_listed);
  return dirs;
}

bool SyncTree::known_below(const wstring &sourcename) const
{
  return state_ != nullptr && state_->knows_below(state_key(sourcename));
}

SyncTree::DirState SyncTree::subtree_state(
    const wstring &name, const wstring &sourcename,
    const Names &target_dirs) const // [SyncTree.md#DirState]
{
  if (!sync_item_.two_way_sync() ||
      target_dirs.contains(
          name)) // a one-way item never lists the target, so it keeps today's path
    return DirState::Both;
  return known_below(with_trailing_char(sourcename, source_separator()) + name)
             ? DirState::DeletedInTarget
             : DirState::NewInSource;
}

bool SyncTree::prepare(const wstring &sourcename, const wstring &targetname,
                       DirState state) // [SyncTree.md#prepare-and-settle]
{
  if (state == DirState::Both || state == DirState::NewInSource)
    return create_target_dir_if_not_exist(targetname);
  return state != DirState::NewInTarget || create_source_dir(sourcename);
}

void SyncTree::settle(const wstring &sourcename, const wstring &targetname,
                      DirState state) // [SyncTree.md#prepare-and-settle]
{
  if (state != DirState::DeletedInSource && state != DirState::DeletedInTarget)
    return;
  const PendingDirRemoval removal{
      state == DirState::DeletedInSource ? targetname : sourcename,
      state == DirState::DeletedInSource ? sync_item_.ssh_target()
                                         : sync_item_.ssh_source()};
  if (state_ != nullptr)
    state_->defer(
        removal); // after the deletions the pass put off, see SyncBase.md#finish_pass
  else
    remove_dir_if_empty(removal.path, removal.ssh);
}

void SyncTree::sync_tree(const wstring &sourcename, const wstring &targetname,
                         const wstring &wildcard, DirState state)
{
  log_debug(L"sync_tree: " + sourcename + L" -> " + targetname);
  if (Synchronize::stopping())
    return;
  try {
    if (!prepare(sourcename, targetname, state))
      return;
    const Names target_dirs = sync_item_.two_way_sync() && target_present(state)
                                  ? list_target_dirs(targetname)
                                  : Names();
    const Names source_names =
        source_present(state)
            ? sync_entries(sourcename, targetname, wildcard, target_dirs)
            : Names();
    if (Synchronize::stopping())
      return;
    if (target_present(state)) // [SyncTree.md#target-only-files-at-this-level]
      sync_target_only_entries(sourcename, targetname, wildcard, source_names);
    sync_target_only_dirs(sourcename, targetname, wildcard, source_names,
                          target_dirs);
    if (!Synchronize::stopping())
      settle(sourcename, targetname, state);
  } catch (const fs::filesystem_error &e) {
    report_failure(sourcename, e);
  } catch (const std::exception &e) {
    log_error(sourcename, targetname, string_to_wstring(e.what()));
    report_sync_error(sourcename + L": " + string_to_wstring(e.what()));
  } catch (...) {
    log_error(sourcename, targetname,
              L" - " + translation::translate("unknown_error"));
    report_sync_error(translation::translate("unknown_error_for") + sourcename);
  }
}

SyncTree::Names
SyncTree::sync_entries(const wstring &sourcename, const wstring &targetname,
                       const wstring &wildcard,
                       const Names &target_dirs) // [SyncTree.md#sync_entries]
{
  Names source_names;
  for (const Entry &entry : list_source(sourcename)) {
    source_names.insert(entry.name);
    sync_entry(entry, sourcename, targetname, wildcard, target_dirs);
    if (Synchronize::stopping())
      break;
  }
  return source_names;
}

void SyncTree::sync_entry(const Entry &entry, const wstring &sourcename,
                          const wstring &targetname, const wstring &wildcard,
                          const Names &target_dirs)
{
  const wstring source =
      with_trailing_char(sourcename, source_separator()) + entry.name;
  if (entry.is_symlink &&
      system_link_skipped(source)) // [SyncBase.md#system_link_skipped]
    return;
  if (entry.is_symlink && links_as_links()) // [SyncTree.md#links-as-links]
    sync_link_entry(entry, source, targetname, wildcard);
  else if (entry.is_symlink && trail_) // [SyncTree.md#followed-links]
    follow_link_entry(entry, source, sourcename, targetname, wildcard,
                      target_dirs);
  else if (entry.is_symlink &&
           !entry.is_regular_file) // [SyncTree.md#symlinks-never-followed]
    log_info(translation::translate("symlink_not_followed"), source);
  else if (entry.is_directory)
    sync_subtree(entry.name, sourcename, targetname, wildcard, target_dirs);
  else if (entry.is_regular_file)
    sync_file_entry(entry.name, sourcename, targetname, wildcard);
  else if (!entry.is_symlink &&
           special_file(source)) // [SyncBase.md#special-files]
    report_sync_hint("special_files_skipped", source);
}

bool SyncTree::special_file(
    const wstring &source) const // [SyncBase.md#special-files]
{
  std::error_code ec;
  return sync_item_.ssh_source() ||
         fs::is_other(fs::symlink_status(source, ec));
}

void SyncTree::sync_link_entry(
    const Entry &entry, const wstring &source, const wstring &targetname,
    const wstring &wildcard) // [SyncTree.md#links-as-links]
{
  if (link_filtered(entry.name, source, sync_item_.ssh_source(),
                    entry.is_directory,
                    wildcard)) // [SyncBase.md#link_filtered]
    return;
  if (!sync_item_.ssh_source() &&
      symlink_util::junction(source)) // [SyncTree.md#junctions]
    return link_tally_.junctions.add(source);
  sync_link(source,
            with_trailing_char(targetname, target_separator()) + entry.name);
}

LinkTally::Count *SyncTree::refused_links(
    symlink_util::FollowRefusal refusal) // [SyncTree.md#followed-links]
{
  switch (refusal) {
  case symlink_util::FollowRefusal::None:
    return nullptr;
  case symlink_util::FollowRefusal::Unresolved:
    return &link_tally_.dangling;
  case symlink_util::FollowRefusal::Loop:
    return &link_tally_.loops;
  case symlink_util::FollowRefusal::IntoTarget:
    return &link_tally_.into_target;
  case symlink_util::FollowRefusal::TooManyLinks:
    break;
  }
  return &link_tally_.too_deep;
}

SyncTree::LinkTarget SyncTree::remote_link_target(const wstring &source) const
{
  const std::optional<SshLink> info = ssh_link_info(source);
  if (!info)
    return {};
  if (!info->resolves)
    return {Leads::Nowhere, {}};
  if (!info->to_directory)
    return {Leads::ToFile, {}};
  const std::optional<wstring> resolved = ssh_real_path(source);
  return resolved ? LinkTarget{Leads::ToDirectory, *resolved}
                  : LinkTarget{Leads::Nowhere, {}};
}

SyncTree::LinkTarget SyncTree::link_target(
    const Entry &entry,
    const wstring &source) const // [SyncTree.md#followed-links]
{
  if (sync_item_.ssh_source())
    return remote_link_target(source);
  if (entry.is_regular_file)
    return {Leads::ToFile, {}};
  std::error_code ec;
  const fs::path resolved = fs::canonical(source, ec);
  return !ec && fs::is_directory(resolved, ec)
             ? LinkTarget{Leads::ToDirectory, resolved}
             : LinkTarget{Leads::Nowhere, {}};
}

void SyncTree::follow_link_entry(
    const Entry &entry, const wstring &source, const wstring &sourcename,
    const wstring &targetname, const wstring &wildcard,
    const Names &target_dirs) // [SyncTree.md#followed-links]
{
  const LinkTarget link = link_target(entry, source);
  if (link.leads == Leads::ToFile)
    return sync_file_entry(entry.name, sourcename, targetname, wildcard);
  if (link.leads == Leads::Unknown ||
      is_excluded(entry.name, sync_item_.exclusions()))
    return;
  if (link.leads == Leads::Nowhere)
    return link_tally_.dangling.add(source);
  if (LinkTally::Count *refused =
          refused_links(trail_->refusal_of(link.directory)))
    return refused->add(source);
  const wstring target =
      with_trailing_char(targetname, target_separator()) + entry.name;
  if (!target_usable(target))
    return;
  trail_->enter_resolved(link.directory);
  sync_tree(source, target, wildcard,
            subtree_state(entry.name, sourcename, target_dirs));
  trail_->leave();
}

void SyncTree::start_trail() // [SyncTree.md#followed-links]
{
  const wstring source =
                    root_path(sync_item_.source(), sync_item_.ssh_source()),
                target =
                    root_path(sync_item_.target(), sync_item_.ssh_target());
  if (!sync_item_.ssh_source()) {
    trail_.emplace(source, sync_item_.ssh_target()
                               ? std::nullopt
                               : std::optional<fs::path>(target));
    return;
  }
  const std::optional<wstring> root = ssh_real_path(source);
  const auto source_account = get_account_from_path(source),
             target_account = sync_item_.ssh_target()
                                  ? get_account_from_path(target)
                                  : std::nullopt;
  const std::optional<wstring> same_server_target =
      source_account && target_account &&
              source_account->name() == target_account->name()
          ? ssh_real_path(target)
          : std::nullopt;
  if (root)
    trail_.emplace(symlink_util::LinkTrail::of_resolved(
        *root, same_server_target ? std::optional<fs::path>(*same_server_target)
                                  : std::nullopt));
}

void SyncTree::sync_subtree(const wstring &name, const wstring &sourcename,
                            const wstring &targetname, const wstring &wildcard,
                            const Names &target_dirs)
{
  if (is_excluded(
          name, sync_item_.exclusions())) // [SyncTree.md#excluded-directories]
    return log_debug(L"Ausgeschlossenes Verzeichnis wird uebersprungen: " +
                     name);
  if (!target_usable(with_trailing_char(targetname, target_separator()) + name))
    return;
  if (trail_)
    trail_->enter_directory(name);
  sync_tree(with_trailing_char(sourcename, source_separator()) + name,
            with_trailing_char(targetname, target_separator()) + name, wildcard,
            subtree_state(name, sourcename, target_dirs));
  if (trail_)
    trail_->leave();
}

void SyncTree::sync_file_entry(const wstring &name, const wstring &sourcename,
                               const wstring &targetname,
                               const wstring &wildcard)
{
  if ((!wildcard.empty() && !wildmatch(name, wildcard)) ||
      is_excluded(name, sync_item_.exclusions()))
    return;
  const wstring target =
      with_trailing_char(targetname, target_separator()) + name;
  if (target_usable(target)) // [SyncBase.md#target_usable]
    sync_file(with_trailing_char(sourcename, source_separator()) + name, target,
              wildcard);
}

void SyncTree::sync_target_only_dirs(
    const wstring &sourcename, const wstring &targetname,
    const wstring &wildcard, const Names &source_names,
    const Names &target_dirs) // [SyncTree.md#target-only-directories]
{
  for (const wstring &name : target_dirs) {
    if (source_names.contains(name) ||
        is_excluded(name, sync_item_.exclusions()))
      continue;
    const wstring source =
        with_trailing_char(sourcename, source_separator()) + name;
    sync_tree(source, with_trailing_char(targetname, target_separator()) + name,
              wildcard,
              known_below(source) ? DirState::DeletedInSource
                                  : DirState::NewInTarget);
    if (Synchronize::stopping())
      break;
  }
}

void SyncTree::operator()()
{
  log_debug(L"SyncTree::operator()()");
  if (follows_links())
    start_trail();
  sync_tree(root_path(sync_item_.source(), sync_item_.ssh_source()),
            root_path(sync_item_.target(), sync_item_.ssh_target()),
            sync_item_.wildcard(), DirState::Both);
  finish_pass();
}

} // namespace AFS_Core

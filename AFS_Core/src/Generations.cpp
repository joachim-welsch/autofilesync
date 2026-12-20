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
#include <filesystem>
#include <functional>
#include <optional>
#include <string_view>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>
module afs_core.generations;
import afs_core.check_path;
import afs_core.sync_base;
import afs_core.sync_file_ssh;
import utilities.logging;
import utilities.str_util;
import utilities.translation;

namespace AFS_Core {

namespace generations {

namespace fs = std::filesystem;
using std::wstring;
using std::wstring_view;

namespace {
constexpr std::size_t MAX_DIGITS = 18; // [Generations.md#numbers]

std::size_t name_begin(const wstring &file)
{
  return file.find_last_of(L"/\\") + 1;
}

wstring prefix_of(const wstring &file)
{
  return file.substr(name_begin(file)) + FATHER_SON_SUFFIX;
}

std::optional<uint64_t>
number_of(wstring_view name, wstring_view prefix) // [Generations.md#numbers]
{
  if (!name.starts_with(prefix))
    return std::nullopt;
  const wstring_view digits = name.substr(prefix.size());
  if (digits.empty() || digits.size() > MAX_DIGITS ||
      !std::ranges::all_of(digits,
                           [](wchar_t c) { return c >= L'0' && c <= L'9'; }))
    return std::nullopt;
  return std::stoull(wstring(digits));
}

wstring generation(const wstring &file, uint64_t number)
{
  return file + FATHER_SON_SUFFIX + std::to_wstring(number);
}

Names local_siblings(const wstring &file)
{
  Names names;
  std::error_code ec;
  for (fs::directory_iterator it(fs::path(file).parent_path(), ec), end;
       !ec && it != end; it.increment(ec))
    names.insert(it->path().filename().wstring());
  return names;
}

Names remote_siblings(const wstring &file)
{
  Names names;
  for (const SshDirEntry &entry :
       ssh_list_dir(file.substr(0, name_begin(file))))
    names.insert(entry.name);
  return names;
}

bool removed(const wstring &path, bool remote)
{
  if (remote)
    return ssh_remove_file(path);
  std::error_code ec;
  return fs::remove(path, ec) && !ec;
}

std::size_t remove_all(const std::vector<wstring> &paths, bool remote)
{
  std::size_t count = 0;
  for (const wstring &path : paths)
    if (removed(path, remote)) {
      log_info(translation::translate("generation_removed"), path);
      ++count;
    } else
      log_warning(translation::translate("generation_not_removed"), path);
  return count;
}

struct Directory { // [Generations.md#prune_target]
  Names names;
  std::vector<wstring> subdirectories;
};
using Wanted = std::function<bool(const wstring &)>;

Directory local_directory(const wstring &path)
{
  Directory directory;
  std::error_code ec;
  for (fs::directory_iterator it(path, ec), end; !ec && it != end;
       it.increment(ec)) {
    directory.names.insert(it->path().filename().wstring());
    if (it->is_directory(ec) && !it->is_symlink(ec))
      directory.subdirectories.push_back(it->path().filename().wstring());
  }
  return directory;
}

Directory remote_directory(const wstring &path)
{
  Directory directory;
  for (const SshDirEntry &entry : ssh_list_dir(path)) {
    directory.names.insert(entry.name);
    if (entry.is_directory && !entry.is_symlink)
      directory.subdirectories.push_back(entry.name);
  }
  return directory;
}

Names replaced_files(const Names &names)
{
  Names files;
  for (const wstring &name : names)
    if (father_son_backup(name))
      files.insert(name.substr(0, name.rfind(FATHER_SON_SUFFIX)));
  return files;
}

std::size_t prune_directory(const wstring &path, const Names &names,
                            bool remote, uint16_t keep, const Wanted &wanted)
{
  std::size_t count = 0;
  for (const wstring &file : replaced_files(names))
    if (wanted(file))
      count += remove_all(surplus(path + file, names, keep), remote);
  return count;
}

struct Walk {
  bool remote;
  bool recursive;
  uint16_t keep;
  Wanted wanted;
};

std::size_t prune_below(const wstring &root, const Walk &walk,
                        const Exclusions &exclusions,
                        const std::atomic<bool> &stop)
{
  const wchar_t separator = walk.remote ? L'/' : fs::path::preferred_separator;
  std::vector<wstring> pending{util::with_trailing_char(root, separator)};
  std::size_t count = 0;
  while (!pending.empty() && !stop) {
    const wstring path = std::move(pending.back());
    pending.pop_back();
    const Directory directory =
        walk.remote ? remote_directory(path) : local_directory(path);
    count += prune_directory(path, directory.names, walk.remote, walk.keep,
                             walk.wanted);
    for (const wstring &name : directory.subdirectories)
      if (walk.recursive && !is_excluded(name, exclusions))
        pending.push_back(path + name + separator);
  }
  return count;
}

bool target_is_directory(const SyncItem &item, const wstring &target)
{
  if (item.sync_item_type() != SyncItemType::File)
    return true;
  std::error_code ec;
  return item.ssh_target() ? ssh_is_directory(target)
                           : fs::is_directory(target, ec);
}

Wanted wanted_in(const SyncItem &item,
                 const wstring &target) // [Generations.md#prune_target]
{
  if (item.sync_item_type() != SyncItemType::File)
    return [wildcard = item.wildcard(),
            exclusions = item.exclusions()](const wstring &name) {
      return (wildcard.empty() || util::wildmatch(name, wildcard)) &&
             !is_excluded(name, exclusions);
    };
  const std::size_t source_name = item.source().find_last_of(L"/\\") + 1;
  return [in_directory = item.source().substr(source_name),
          named = target.substr(name_begin(target))](const wstring &name) {
    return name == in_directory || name == named;
  };
}
} // namespace

Names siblings(const wstring &file, bool remote) // [Generations.md#siblings]
{
  return remote ? remote_siblings(file) : local_siblings(file);
}

std::vector<uint64_t> numbers(const wstring &file, const Names &siblings)
{
  const wstring prefix = prefix_of(file);
  std::vector<uint64_t> found;
  for (const wstring &name : siblings)
    if (const std::optional<uint64_t> number = number_of(name, prefix))
      found.push_back(*number);
  std::ranges::sort(found);
  return found;
}

wstring next(const wstring &file,
             const Names &siblings) // [Generations.md#next]
{
  const std::vector<uint64_t> taken = numbers(file, siblings);
  return generation(file, taken.empty() ? 1 : taken.back() + 1);
}

wstring next(const wstring &file, bool remote)
{
  return next(file, siblings(file, remote));
}

std::vector<wstring> surplus(const wstring &file, const Names &siblings,
                             uint16_t keep) // [Generations.md#surplus]
{
  const std::vector<uint64_t> taken = numbers(file, siblings);
  std::vector<wstring> oldest;
  if (keep == 0 || taken.size() <= keep)
    return oldest;
  for (std::size_t i = 0; i < taken.size() - keep; ++i)
    oldest.push_back(generation(file, taken[i]));
  return oldest;
}

void prune(const wstring &file, bool remote,
           uint16_t keep) // [Generations.md#prune]
{
  if (keep == 0)
    return;
  remove_all(surplus(file, siblings(file, remote), keep), remote);
}

std::size_t
prune_target(const SyncItem &item,
             const std::atomic<bool> &stop) // [Generations.md#prune_target]
{
  if (!item.father_son_principle() || item.max_generations() == 0 ||
      item.target().empty())
    return 0;
  const wstring target =
      item.ssh_target() ? item.target() : without_volume_spec(item.target());
  const bool directory = target_is_directory(item, target);
  const Walk walk{item.ssh_target(),
                  item.sync_item_type() == SyncItemType::Tree,
                  item.max_generations(), wanted_in(item, target)};
  return prune_below(directory ? target : target.substr(0, name_begin(target)),
                     walk, item.exclusions(), stop);
}

} // namespace generations

} // namespace AFS_Core

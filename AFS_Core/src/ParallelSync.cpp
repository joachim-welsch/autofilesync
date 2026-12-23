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
#include <chrono>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>
module afs_core.parallel_sync;
import afs_core.check_path;
import afs_core.config;
import afs_core.device;
import afs_core.settings;
import afs_core.ssh_account;
import afs_core.sync_item;
import utilities.cpu_topology;
import utilities.str_util;

namespace AFS_Core {

namespace parallel_sync {

namespace {
namespace fs = std::filesystem;
using std::wstring;
using Steps = std::vector<wstring>;

struct Place { // [ParallelSync.md#Place]
  std::string account;
  Steps steps;
};

wstring comparable(wstring name) // [ParallelSync.md#letter-case]
{
#if defined(WIN32) || defined(_MACOS)
  std::ranges::transform(name, name.begin(),
                         [](wchar_t c) { return std::towlower(c); });
#endif
  return name;
}

Steps steps_of(const fs::path &path)
{
  Steps steps;
  for (const fs::path &step : path)
    if (!step.empty() && step != ".")
      steps.push_back(comparable(step.wstring()));
  return steps;
}

fs::path resolved(const fs::path &path) // [ParallelSync.md#resolved]
{
  std::error_code ec;
  const fs::path canonical = fs::weakly_canonical(path, ec);
  return ec ? path.lexically_normal() : canonical;
}

std::optional<Place> place_of(const SyncPath *side)
{
  if (side == nullptr || side->path().empty())
    return std::nullopt;
  if (const auto *ssh = dynamic_cast<const SshPath *>(side)) {
    const std::string &account = ssh->account().name();
    return Place{account,
                 steps_of(fs::path(side->path().substr(account.size() + 1))
                              .lexically_normal())};
  }
  return Place{{}, steps_of(resolved(without_volume_spec(side->path())))};
}

std::vector<Place> places_of(const SyncItem &item)
{
  std::vector<Place> places;
  for (const SyncPath *side : {item.source_path(), item.target_path()})
    if (std::optional<Place> place = place_of(side))
      places.push_back(std::move(*place));
  return places;
}

bool touch(const Place &one, const Place &other) // [ParallelSync.md#overlap]
{
  if (one.account != other.account)
    return false;
  const Steps &shorter =
      one.steps.size() <= other.steps.size() ? one.steps : other.steps;
  const Steps &longer = &shorter == &one.steps ? other.steps : one.steps;
  return std::ranges::mismatch(shorter, longer).in1 == shorter.end();
}

bool local(const Place &place) { return place.account.empty(); }

bool reaches_anywhere(
    const SyncItem &item,
    const std::vector<Place> &places) // [ParallelSync.md#links]
{
  return item.symlink_mode() == SymlinkMode::Follow &&
         std::ranges::any_of(places, local);
}

std::set<std::string> accounts_of(const SyncItem &item)
{
  std::set<std::string> accounts;
  for (const Place &place : places_of(item))
    if (!local(place))
      accounts.insert(place.account);
  return accounts;
}

unsigned items_per(const std::string &account) // [ParallelSync.md#admits]
{
  const std::optional<Device> device = Config::instance().find_device(account);
  return device && !device->computer() ? ITEMS_PER_PHONE : ITEMS_PER_ACCOUNT;
}

unsigned uses_of(const std::string &account,
                 const std::vector<SyncItem> &running)
{
  const auto uses = [&account](const SyncItem &item) {
    return accounts_of(item).contains(account);
  };
  return static_cast<unsigned>(std::ranges::count_if(running, uses));
}

bool account_free(const std::string &account,
                  const std::vector<SyncItem> &running)
{
  return uses_of(account, running) < items_per(account);
}

constexpr uint64_t BYTES_PER_KB = 1024;
#ifdef _TEST
std::optional<SegmentPolicy>
    policy_for_test; // set before a synchronisation starts
#endif
} // namespace

unsigned
free_streams(const std::vector<SyncItem> &running,
             const std::string &account) // [ParallelSync.md#free_streams]
{
  const unsigned used = uses_of(account, running);
  const unsigned most = items_per(account);
  return used < most ? most - used : 0;
}

SegmentPolicy
segment_policy(const Settings &settings) // [ParallelSync.md#segment_policy]
{
#ifdef _TEST
  if (policy_for_test)
    return *policy_for_test;
#endif
  SegmentPolicy policy;
  policy.rate_limit = settings.transfer_limit_kb() * BYTES_PER_KB;
  return policy;
}

#ifdef _TEST
void set_segment_policy_for_test(std::optional<SegmentPolicy> policy)
{
  policy_for_test = std::move(policy);
}
#endif

unsigned automatic_workers() // [ParallelSync.md#automatic_workers]
{
  return std::clamp(cpu_topology::physical_cores(), MIN_WORKERS,
                    MAX_AUTOMATIC_WORKERS);
}

unsigned max_workers() // [ParallelSync.md#max_workers]
{
  return std::clamp(std::thread::hardware_concurrency(), automatic_workers(),
                    MAX_WORKERS);
}

unsigned
worker_count(const Settings &settings) // [ParallelSync.md#worker_count]
{
  if (!settings.parallel_sync())
    return 1;
  if (settings.worker_threads() == 0)
    return automatic_workers();
  return std::clamp<unsigned>(settings.worker_threads(), MIN_WORKERS,
                              max_workers());
}

bool may_run_together(
    const SyncItem &one,
    const SyncItem &other) // [ParallelSync.md#may_run_together]
{
  const std::vector<Place> places = places_of(one);
  const std::vector<Place> other_places = places_of(other);
  if ((reaches_anywhere(one, places) &&
       std::ranges::any_of(other_places, local)) ||
      (reaches_anywhere(other, other_places) &&
       std::ranges::any_of(places, local)))
    return false;
  for (const Place &place : places)
    for (const Place &other_place : other_places)
      if (touch(place, other_place))
        return false;
  return true;
}

bool admits(const std::vector<SyncItem> &running,
            const SyncItem &candidate) // [ParallelSync.md#admits]
{
  const auto compatible = [&candidate](const SyncItem &item) {
    return may_run_together(item, candidate);
  };
  const auto free = [&running](const std::string &account) {
    return account_free(account, running);
  };
  return std::ranges::all_of(running, compatible) &&
         std::ranges::all_of(accounts_of(candidate), free);
}

} // namespace parallel_sync

} // namespace AFS_Core

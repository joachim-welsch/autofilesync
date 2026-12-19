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
module;
#include <UtilitiesConfig.h>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <set>
#include <thread>
#include <utility>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <cstdint>
#include <optional>
module afs_desktop.local_presence;
import afs_core.sync_item;
import afs_core.check_path;

using std::wstring;

namespace {
constexpr std::chrono::seconds CHECK_INTERVAL{2};
constexpr std::chrono::milliseconds END_PATIENCE{300};  // [LocalPresence.md#end]
using Side = std::pair<wstring, bool>;  // path, is source
}

struct LocalPresence::State {
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<Side> watched;
    std::set<Side> missing;
    bool rewatched = false;
    bool stop = false;
    bool ended = false;
};

LocalPresence::LocalPresence(Check check)
    : state_(std::make_shared<State>())
{
    if (!check)
        check = [](const wstring& path, bool must_exist) { return AFS_Core::CheckPath().path_exists(path, must_exist); };
    std::thread(run, state_, std::move(check)).detach();  // [LocalPresence.md#state]
}

LocalPresence::~LocalPresence()
{
    std::unique_lock lock(state_->mutex);
    state_->stop = true;
    state_->changed.notify_all();
    state_->changed.wait_for(lock, END_PATIENCE, [this] { return state_->ended; });
}

void LocalPresence::watch(std::vector<wstring> sources, std::vector<wstring> targets)
{
    std::vector<Side> watched;
    for (wstring& path : sources)
        watched.emplace_back(std::move(path), true);
    for (wstring& path : targets)
        watched.emplace_back(std::move(path), false);
    const std::lock_guard lock(state_->mutex);
    state_->watched = std::move(watched);
    state_->rewatched = true;
    state_->changed.notify_all();
}

bool LocalPresence::missing(const wstring& path, bool source) const
{
    const std::lock_guard lock(state_->mutex);
    return state_->missing.contains({path, source});
}

void LocalPresence::run(std::shared_ptr<State> state, Check check)
{
    std::unique_lock lock(state->mutex);
    while (!state->stop) {
        const std::vector<Side> watched = state->watched;
        state->rewatched = false;
        lock.unlock();
        std::set<Side> missing;  // [LocalPresence.md#state] checked without the lock: a check may take long
        for (const Side& side : watched) {
            if (!check(side.first, side.second))
                missing.insert(side);
        }
        lock.lock();
        if (!state->rewatched)
            state->missing = std::move(missing);
        state->changed.wait_for(lock, CHECK_INTERVAL, [&state] { return state->stop || state->rewatched; });
    }
    state->ended = true;
    state->changed.notify_all();
}

bool LocalPresence::remote(const std::wstring& path)  // [LocalPresence.md#remote]
{
    return AFS_Core::SyncItem(L"", AFS_Core::SyncItemType::Tree, path, L"", L"*").ssh_source();
}

void LocalPresence::watch(const std::vector<AFS_Core::SyncItem>& items)  // [LocalPresence.md#watch]
{
    std::vector<std::wstring> sources, targets;
    for (const AFS_Core::SyncItem& item : items) {
        if (!remote(item.source()))
            sources.push_back(item.source());
        if (!remote(item.target()))
            targets.push_back(item.target());
    }
    watch(std::move(sources), std::move(targets));
}

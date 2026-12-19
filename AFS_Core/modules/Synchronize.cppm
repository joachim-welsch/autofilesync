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

#include <memory>
#include <string>
#include <thread>
#include <atomic>
#include <set>
#include <map>
#include <chrono>
#include <mutex>
#include <condition_variable>
#include <UtilitiesConfig.h>
#include <exception>
#include <stack>
#include <cstdint>
#include <utility>
#include <vector>
#include <fstream>
#ifdef _WXWIDGETS
    #include <wx/app.h>
#endif
export module afs_core.synchronize;
export import :controler;
export import afs_core.config;
export import afs_core.sync_message;
export import afs_core.change_watcher;
export import afs_core.check_path;
export import afs_core.sync_arbiter;
export import afs_core.sync_plan;
export import afs_core.global;
export import utilities.thread_save_stack;
export import utilities.logging;
export import afs_core.sync_item;
export import afs_core.copy_log;

export namespace AFS_Core {



class Synchronize {
    using MessageStack = ThreadSaveStack<SyncMessage>;

    static std::atomic<Synchronize*>    this_;
    static std::atomic_bool stop_;
    std::atomic<SyncType>   sync_type_;
    std::size_t             count_files_ = 0;
    SyncControler*          sync_controler_ = nullptr;
    std::thread             thread_;
    std::atomic_bool        stop_request_{false};
    MessageStack            messages_;
    std::atomic<uint64_t>   copied_bytes_{0};  // [Synchronize.md#copied_bytes_]
    CheckPath               check_path_;
    std::mutex              cv_mutex_;
    std::condition_variable cv_;
    SyncRole                role_ = SyncRole::Foreground;  // [Synchronize.md#role_]
    bool                    mass_deletion_approved_ = false;  // [Synchronize.md#mass-deletion-approved]
    SyncArbiter             arbiter_{SyncRole::Foreground};
    SyncPlan                plan_;  // [Synchronize.md#preview]
    std::vector<UnreachableItem> unreachable_;  // [Synchronize.md#unreachable_]
    std::vector<LogMessage> notes_;  // [Synchronize.md#notes]
    std::unique_ptr<ChangeWatcher> watcher_;  // [Synchronize.md#watcher_]
    std::string             device_filter_;  // [Synchronize.md#device-filter]
    std::atomic_bool        finished_{false};  // [Synchronize.md#finished]
#ifdef _TEST
    std::atomic<int>        loop_iterations_{0}; // counts do-while passes of operator()(), for race regression tests
#endif

    struct SshTargetDirCacheEntry {
        bool is_dir;
        std::chrono::steady_clock::time_point checked;
    };
    std::map<std::wstring, SshTargetDirCacheEntry> ssh_target_dir_cache_;  // [Synchronize.md#ssh_target_dir_cache_]
    std::map<std::wstring, bool> item_reachable_;  // [Synchronize.md#item_reachable_]
    std::map<std::wstring, std::size_t> known_files_;  // [Synchronize.md#sync-state]
    struct GenerationsPruned {
        uint16_t limit;
        std::chrono::steady_clock::time_point at;
    };
    std::map<std::wstring, GenerationsPruned> generations_pruned_;  // [Synchronize.md#prune_generations]

    bool has_controler() const;
    bool is_ssh_target_dir(const std::wstring& target);
    bool touches_nothing() const { return sync_type_ == SyncType::CountFiles || sync_type_ == SyncType::Preview; }
    void sync_items();
    void sync_item(SyncItem& i);
    void watch_items();  // [Synchronize.md#watcher_]
    bool due(const SyncItem& i);  // [Synchronize.md#due]
    void run_sync_item(SyncItem& i);
    void report_unreachable(const SyncItem& i);
    void run_reachable_item(const SyncItem& i);
    void prune_generations(const SyncItem& i);  // [Synchronize.md#prune_generations]
    bool write_protected(const SyncItem& i) const;  // [Synchronize.md#write-protected]
    void report_protected(const char* message_id, const std::wstring& path) const;  // [Synchronize.md#write-protected]
    bool target_vanished(const SyncItem& i) const;  // [Synchronize.md#vanished-target]
    void pass_aborted(const std::wstring& reason);  // [Synchronize.md#pass-aborted]
    void report_sync_item(SyncItem& i);  // [Synchronize.md#record_last_run]
    LastRun last_run_of(const SyncItem& i, const SyncReport& report) const;
#ifdef _TEST
public:
#endif
    bool pause_elapsed(const SyncItem&);
    bool path_exists(const std::wstring& pathname) const;
    Synchronize() = default;
    Synchronize(SyncType sync_type, SyncControler* sc = nullptr, SyncRole role = SyncRole::Foreground, bool mass_deletion_approved = false, const std::string& device_filter = {});
    bool device_item(const SyncItem& i, std::string& device_id) const;  // [Synchronize.md#device-items]
    bool stop_requested() const;
    static void stop();  // [Synchronize.md#stop]
protected:
    std::size_t count_files() const;
#ifdef _TEST
public:
    static void start();
#endif
    void operator()();
public:
    static Synchronize* create(SyncType sync_type, SyncControler* sc = nullptr, SyncRole role = SyncRole::Foreground, bool mass_deletion_approved = false, const std::string& device_filter = {});  // [Synchronize.md#mass-deletion-approved]
    static void wake();  // [Synchronize.md#device-items] a serving phone need not wait for the tick
    bool finished() const { return finished_; }  // [Synchronize.md#finished]
    static bool has_instance();
    static Synchronize& instance();
    static void destroy();
    virtual ~Synchronize();

    #ifdef _TEST
        void start_logging(LogLevel, const std::wstring& lfname);
        int loop_iterations() const { return loop_iterations_; }
        const std::vector<UnreachableItem>& unreachable() const { return unreachable_; }  // the hand-off to the controller is wx-only, tests read it here
        const SyncPlan& plan() const { return plan_; }  // same reason
        const std::vector<LogMessage>& notes() const { return notes_; }
    #endif
    static void set_progress_message(const std::wstring&, const std::wstring& file, int64_t sourcesize);
    static void report_copied_bytes(uint64_t bytes);  // [Synchronize.md#copied_bytes_]
    static void note(LogLevel level, const std::wstring& text);  // [Synchronize.md#notes]
    SyncMessage get_message();
    uint64_t copied_bytes() const;
    SyncControler& sync_controler() const;
    static bool stopping();
    class StopOverride {  // [Synchronize.md#StopOverride]
        const std::atomic<bool>* previous_;
    public:
        explicit StopOverride(const std::atomic<bool>& stop);
        ~StopOverride();
        StopOverride(const StopOverride&) = delete;
        StopOverride& operator=(const StopOverride&) = delete;
    };
    friend class SyncControler;
};

inline
bool Synchronize::stop_requested() const
{
    return stop_request_.load();
}

} // namespace AFS_Core

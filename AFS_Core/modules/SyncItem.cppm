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

#include <string>
#include <set>
#include <vector>
#include <chrono>
#include <memory>
#include <optional>
export module afs_core.sync_item;
export import afs_core.ssh_account;
export import afs_core.schedule;

export extern "C++" namespace AFS_Core
{

  enum class SSHPATH { none, source, dest, both };

  enum class SymlinkMode {
    FileContent,
    AsLink,
    Follow
  }; // [SyncItem.md#symlink_mode_]

  std::wstring symlink_mode_to_str(SymlinkMode); // translated, for display
  std::wstring symlink_mode_key(
      SymlinkMode); // untranslated, for the configuration file
  SymlinkMode str_to_symlink_mode(
      const std::wstring &); // [SyncItem.md#symlink_mode_]

  class SyncFlags {
    bool del_aftercopy_ = false;
    bool two_way_sync_ = false;
    bool copy_when_target_newer_ = false;
    bool father_son_principle_ = false;
    bool delete_in_target_ = false;
    bool backup_proof_ = false;
    bool encrypt_target_ = false;     // [SyncItem.md#encrypt_target_]
    bool sync_empty_files_ = false;   // [SyncItem.md#sync_empty_files_]
    bool warn_if_unreachable_ = true; // [SyncItem.md#warn_if_unreachable_]
    bool track_moves_ = false;        // [SyncItem.md#track_moves_]
    bool conflict_copies_ = true;     // [SyncItem.md#conflict_copies_]
    bool watch_changes_ = false;      // [SyncItem.md#watch_changes_]
    bool enabled_ = true;
    SymlinkMode symlink_mode_ =
        SymlinkMode::FileContent; // [SyncItem.md#symlink_mode_]
    uint16_t sync_cycle_ = 60;
    uint16_t max_generations_ = 0; // [SyncItem.md#max_generations_]
    Schedule schedule_;            // [SyncItem.md#schedule_]
    uint32_t max_file_mb_ = 0;     // [SyncItem.md#max_file_mb_]
  public:
    SyncFlags() = default;
    SyncFlags(bool del_aftercopy, bool tws, bool cwtn, bool fsp, bool enabled);
    bool del_aftercopy() const;
    void del_aftercopy(bool v);
    bool two_way_sync() const;
    void two_way_sync(bool v);
    bool copy_when_target_newer() const;
    void copy_when_target_newer(bool v);
    bool father_son_principle() const;
    void father_son_principle(bool v);
    bool delete_in_target() const;
    void delete_in_target(bool v);
    uint16_t max_generations() const; // [SyncItem.md#max_generations_]
    void max_generations(uint16_t v);
    bool encrypt_target() const; // [SyncItem.md#encrypt_target_]
    void encrypt_target(bool v);
    uint32_t max_file_mb() const
    {
      return max_file_mb_;
    } // [SyncItem.md#max_file_mb_]
    void max_file_mb(uint32_t v) { max_file_mb_ = v; }
    const Schedule &schedule() const
    {
      return schedule_;
    } // [SyncItem.md#schedule_]
    void schedule(const Schedule &v) { schedule_ = v.normalized(); }
    bool backup_proof() const;
    void backup_proof(bool v);
    bool sync_empty_files() const;
    void sync_empty_files(bool v);
    bool warn_if_unreachable() const;
    void warn_if_unreachable(bool v);
    bool track_moves() const;
    void track_moves(bool v);
    bool conflict_copies() const;
    void conflict_copies(bool v);
    bool watch_changes() const;
    void watch_changes(bool v);
    SymlinkMode symlink_mode() const;
    void symlink_mode(SymlinkMode v);
    bool enabled() const;
    void enabled(bool v);
  };

  enum class CompareItem { size, time, content };
  inline constexpr uint16_t DEFAULT_TIME_TOLERANCE_SECONDS =
      2; // [SyncItem.md#time_tolerance_seconds_]

  class CompareItems : std::set<CompareItem> {
    uint16_t time_tolerance_seconds_ =
        DEFAULT_TIME_TOLERANCE_SECONDS; // [SyncItem.md#time_tolerance_seconds_]
  public:
    CompareItems();
    void set(const std::wstring &name, bool value);
    bool size() const;
    bool time() const;
    bool content() const;
    void size(bool);
    void time(bool);
    void content(bool);
    uint16_t time_tolerance_seconds() const { return time_tolerance_seconds_; }
    void time_tolerance_seconds(uint16_t seconds)
    {
      time_tolerance_seconds_ = seconds;
    }
  };

  enum class SyncPathType { Filesystem, Ssh };

  class SyncPath {
    SyncPathType type_;

  protected:
    explicit SyncPath(SyncPathType type) : type_(type) {}

  public:
    virtual ~SyncPath() = default;
    virtual std::wstring path() const = 0;
    virtual std::unique_ptr<SyncPath> clone() const = 0; // [SyncItem.md#clone]
    SyncPathType type() const { return type_; }
  };

  class FilesystemPath : public SyncPath {
    std::wstring path_;

  public:
    FilesystemPath();
    explicit FilesystemPath(const std::wstring &path);
    std::wstring path() const override;
    std::unique_ptr<SyncPath> clone() const override;
    void set_path(const std::wstring &path);
  };

  class SshPath : public SyncPath {
    SshAccount account_;
    std::wstring path_;

  public:
    SshPath();
    SshPath(const SshAccount &account, const std::wstring &path);
    std::wstring path() const override;
    std::unique_ptr<SyncPath> clone() const override;
    void set_path(const std::wstring &path);
    const SshAccount &account() const;
    void set_account(const SshAccount &account);
  };

  class Exclusions : public std::vector<std::wstring> {
  public:
  };

  inline constexpr const wchar_t *PART_SUFFIX =
      L".afs-part"; // [SyncFileSsh.md#part-files]
  bool is_excluded(const std::wstring &name,
                   const Exclusions &exclusions); // [SyncItem.md#is_excluded]

  enum class SyncItemType { Undefined, File, Dir, Tree };

  std::wstring sync_item_type_to_str(SyncItemType); // translated, for display
  std::wstring sync_item_type_key(
      SyncItemType); // untranslated, for the configuration file
  SyncItemType str_to_sync_item_type(const std::wstring &);

  struct LastRun { // [SyncItem.md#LastRun]
    bool reachable = true;
    std::size_t errors = 0;
    std::wstring first_error;
    std::optional<std::size_t> known_files; // [SyncItem.md#known_files]
  };

  class SyncItem {
    using TimePoint = std::chrono::steady_clock::time_point;
    using SyncPathPtr = std::unique_ptr<SyncPath>;
    std::wstring name_; // key field
    SyncItemType type_ = SyncItemType::Undefined;
    SyncPathPtr source_;
    SyncPathPtr target_;
    std::wstring wildcard_;
    SyncFlags flags_;
    CompareItems compare_items_;
    Exclusions exclusions_;
    uint16_t sync_cycle_ = 60;
    TimePoint last_sync_ =
        (TimePoint::
             min)(); // not persisted; min makes the first sync run immediately
    std::optional<LastRun> last_run_; // not persisted
    SshPath *ssh_path(const std::unique_ptr<SyncPath> &path) const;

  public:
    SyncItem() = default;
    SyncItem(const SyncItem &other);
    SyncItem &operator=(const SyncItem &other);
    SyncItem(SyncItem &&) = default;
    SyncItem &operator=(SyncItem &&) = default;
    SyncItem(const std::wstring &name, SyncItemType type, const std::wstring &s,
             const std::wstring &t, const std::wstring &w);
    SyncItem(const std::wstring &name, SyncItemType type, const std::wstring &s,
             const std::wstring &t, const std::wstring &w, const Exclusions &e,
             bool del_aftercopy, bool tws, bool cwtn, bool fsp, bool enabled,
             const CompareItems &);
    SyncItem(const std::wstring &name, SyncItemType type, const std::wstring &s,
             const std::wstring &t, const std::wstring &w, const Exclusions &e,
             const SyncFlags &sync_flags, const CompareItems &);
    bool operator==(const SyncItem &o) const;
    std::wstring name() const;
    void name(const std::wstring &n);
    std::wstring source() const;
    bool ssh_source() const;
    void source(const std::wstring &s);
    std::wstring target() const;
    bool ssh_target() const;
    void target(const std::wstring &t);
    const SyncPath *source_path() const;
    const SyncPath *target_path() const;
    void set_source_path(SyncPathPtr path);
    void set_target_path(SyncPathPtr path);
    std::wstring wildcard() const;
    void wildcard(const std::wstring &w);
    bool del_aftercopy() const;
    void del_aftercopy(bool d);
    bool two_way_sync() const;
    void two_way_sync(bool t);
    bool copy_when_target_newer() const;
    void copy_when_target_newer(bool c);
    bool father_son_principle() const;
    void father_son_principle(bool f);
    bool delete_in_target() const;
    void delete_in_target(bool d);
    uint16_t max_generations() const; // [SyncItem.md#max_generations_]
    void max_generations(uint16_t m);
    bool encrypt_target() const; // [SyncItem.md#encrypt_target_]
    void encrypt_target(bool e);
    uint32_t max_file_mb() const
    {
      return flags_.max_file_mb();
    } // [SyncItem.md#max_file_mb_]
    void max_file_mb(uint32_t m) { flags_.max_file_mb(m); }
    const Schedule &schedule() const
    {
      return flags_.schedule();
    } // [SyncItem.md#schedule_]
    void schedule(const Schedule &s) { flags_.schedule(s); }
    bool backup_proof() const;
    void backup_proof(bool b);
    bool sync_empty_files() const;
    void sync_empty_files(bool s);
    bool warn_if_unreachable() const;
    void warn_if_unreachable(bool w);
    bool track_moves() const; // [SyncItem.md#track_moves_]
    void track_moves(bool t);
    bool conflict_copies() const; // [SyncItem.md#conflict_copies_]
    void conflict_copies(bool c);
    bool watch_changes() const; // [SyncItem.md#watch_changes_]
    void watch_changes(bool w);
    SymlinkMode symlink_mode() const; // [SyncItem.md#symlink_mode_]
    void symlink_mode(SymlinkMode m);
    bool enabled() const;
    void enabled(bool e);
    SyncItemType sync_item_type() const;
    std::wstring item_type_str() const;
    void sync_item_type(SyncItemType t);
    SyncFlags flags() const;
    void flags(const SyncFlags &sf);
    CompareItems compare_items() const;
    void compare_items(const CompareItems &ci);
    void add_exclusion(const std::wstring &excl);
    void exclusions(const Exclusions &exc);
    Exclusions exclusions() const;
    void sync_cycle(uint16_t p);
    uint16_t sync_cycle() const;
    void set_last_sync();
    TimePoint last_sync() const;
    void last_run(const LastRun &run) { last_run_ = run; }
    const std::optional<LastRun> &last_run() const { return last_run_; }
    SSHPATH ssh_path_type() const;
    [[nodiscard]] bool rename_ssh_account_reference(
        const std::string &old_name,
        const SshAccount
            &new_account); // [SyncItem.md#rename_ssh_account_reference]
    bool references_ssh_account(const std::string &name) const;
  };

  using SyncItems = std::vector<SyncItem>;

  inline bool SyncFlags::del_aftercopy() const { return del_aftercopy_; }
  inline void SyncFlags::del_aftercopy(bool v) { del_aftercopy_ = v; }
  inline bool SyncFlags::two_way_sync() const { return two_way_sync_; }
  inline void SyncFlags::two_way_sync(bool v) { two_way_sync_ = v; }
  inline bool SyncFlags::copy_when_target_newer() const
  {
    return copy_when_target_newer_;
  }
  inline void SyncFlags::copy_when_target_newer(bool v)
  {
    copy_when_target_newer_ = v;
  }
  inline bool SyncFlags::father_son_principle() const
  {
    return father_son_principle_;
  }
  inline void SyncFlags::father_son_principle(bool v)
  {
    father_son_principle_ = v;
  }
  inline bool SyncFlags::delete_in_target() const { return delete_in_target_; }
  inline void SyncFlags::delete_in_target(bool v) { delete_in_target_ = v; }
  inline uint16_t SyncFlags::max_generations() const
  {
    return max_generations_;
  }
  inline void SyncFlags::max_generations(uint16_t v) { max_generations_ = v; }
  inline bool SyncFlags::encrypt_target() const { return encrypt_target_; }
  inline void SyncFlags::encrypt_target(bool v) { encrypt_target_ = v; }
  inline bool SyncFlags::backup_proof() const { return backup_proof_; }
  inline void SyncFlags::backup_proof(bool v) { backup_proof_ = v; }
  inline bool SyncFlags::sync_empty_files() const { return sync_empty_files_; }
  inline void SyncFlags::sync_empty_files(bool v) { sync_empty_files_ = v; }
  inline bool SyncFlags::warn_if_unreachable() const
  {
    return warn_if_unreachable_;
  }
  inline void SyncFlags::warn_if_unreachable(bool v)
  {
    warn_if_unreachable_ = v;
  }
  inline bool SyncFlags::track_moves() const { return track_moves_; }
  inline void SyncFlags::track_moves(bool v) { track_moves_ = v; }
  inline bool SyncFlags::conflict_copies() const { return conflict_copies_; }
  inline void SyncFlags::conflict_copies(bool v) { conflict_copies_ = v; }
  inline bool SyncFlags::watch_changes() const { return watch_changes_; }
  inline void SyncFlags::watch_changes(bool v) { watch_changes_ = v; }
  inline SymlinkMode SyncFlags::symlink_mode() const { return symlink_mode_; }
  inline void SyncFlags::symlink_mode(SymlinkMode v) { symlink_mode_ = v; }
  inline bool SyncFlags::enabled() const { return enabled_; }
  inline void SyncFlags::enabled(bool v) { enabled_ = v; }

  inline bool SyncItem::operator==(const SyncItem &o) const
  {
    return o.name_ == name_;
  }
  inline std::wstring SyncItem::name() const { return name_; }
  inline void SyncItem::name(const std::wstring &n) { name_ = n; }
  inline std::wstring SyncItem::source() const
  {
    return source_ ? source_->path() : L"";
  }
  inline bool SyncItem::ssh_source() const
  {
    return source_ && source_->type() == SyncPathType::Ssh;
  }
  inline std::wstring SyncItem::target() const
  {
    return target_ ? target_->path() : L"";
  }
  inline bool SyncItem::ssh_target() const
  {
    return target_ && target_->type() == SyncPathType::Ssh;
  }
  inline const SyncPath *SyncItem::source_path() const { return source_.get(); }
  inline const SyncPath *SyncItem::target_path() const { return target_.get(); }
  inline void SyncItem::set_source_path(SyncPathPtr path)
  {
    source_ = std::move(path);
  }
  inline void SyncItem::set_target_path(SyncPathPtr path)
  {
    target_ = std::move(path);
  }
  inline std::wstring SyncItem::wildcard() const { return wildcard_; }
  inline void SyncItem::wildcard(const std::wstring &w) { wildcard_ = w; }
  inline bool SyncItem::del_aftercopy() const { return flags_.del_aftercopy(); }
  inline void SyncItem::del_aftercopy(bool d) { flags_.del_aftercopy(d); }
  inline bool SyncItem::two_way_sync() const { return flags_.two_way_sync(); }
  inline void SyncItem::two_way_sync(bool t) { flags_.two_way_sync(t); }
  inline bool SyncItem::copy_when_target_newer() const
  {
    return flags_.copy_when_target_newer();
  }
  inline void SyncItem::copy_when_target_newer(bool c)
  {
    flags_.copy_when_target_newer(c);
  }
  inline bool SyncItem::father_son_principle() const
  {
    return flags_.father_son_principle();
  }
  inline void SyncItem::father_son_principle(bool f)
  {
    flags_.father_son_principle(f);
  }
  inline bool SyncItem::delete_in_target() const
  {
    return flags_.delete_in_target();
  }
  inline void SyncItem::delete_in_target(bool d) { flags_.delete_in_target(d); }
  inline uint16_t SyncItem::max_generations() const
  {
    return flags_.max_generations();
  }
  inline void SyncItem::max_generations(uint16_t m)
  {
    flags_.max_generations(m);
  }
  inline bool SyncItem::encrypt_target() const
  {
    return flags_.encrypt_target();
  }
  inline void SyncItem::encrypt_target(bool e) { flags_.encrypt_target(e); }
  inline bool SyncItem::backup_proof() const { return flags_.backup_proof(); }
  inline void SyncItem::backup_proof(bool b) { flags_.backup_proof(b); }
  inline bool SyncItem::sync_empty_files() const
  {
    return flags_.sync_empty_files();
  }
  inline void SyncItem::sync_empty_files(bool s) { flags_.sync_empty_files(s); }
  inline bool SyncItem::warn_if_unreachable() const
  {
    return flags_.warn_if_unreachable();
  }
  inline void SyncItem::warn_if_unreachable(bool w)
  {
    flags_.warn_if_unreachable(w);
  }
  inline bool SyncItem::track_moves() const { return flags_.track_moves(); }
  inline void SyncItem::track_moves(bool t) { flags_.track_moves(t); }
  inline bool SyncItem::conflict_copies() const
  {
    return flags_.conflict_copies();
  }
  inline void SyncItem::conflict_copies(bool c) { flags_.conflict_copies(c); }
  inline bool SyncItem::watch_changes() const { return flags_.watch_changes(); }
  inline void SyncItem::watch_changes(bool w) { flags_.watch_changes(w); }
  inline SymlinkMode SyncItem::symlink_mode() const
  {
    return flags_.symlink_mode();
  }
  inline void SyncItem::symlink_mode(SymlinkMode m) { flags_.symlink_mode(m); }
  inline bool SyncItem::enabled() const { return flags_.enabled(); }
  inline void SyncItem::enabled(bool e) { flags_.enabled(e); }
  inline std::wstring SyncItem::item_type_str() const
  {
    return sync_item_type_to_str(type_);
  }
  inline void SyncItem::sync_item_type(SyncItemType t) { type_ = t; }
  inline SyncFlags SyncItem::flags() const { return flags_; }
  inline void SyncItem::flags(const SyncFlags &sf) { flags_ = sf; }
  inline CompareItems SyncItem::compare_items() const { return compare_items_; }
  inline void SyncItem::compare_items(const CompareItems &ci)
  {
    compare_items_ = ci;
  }
  inline void SyncItem::add_exclusion(const std::wstring &excl)
  {
    exclusions_.push_back(excl);
  }
  inline void SyncItem::exclusions(const Exclusions &exc) { exclusions_ = exc; }
  inline Exclusions SyncItem::exclusions() const { return exclusions_; }
  inline void SyncItem::sync_cycle(uint16_t p) { sync_cycle_ = p; }
  inline uint16_t SyncItem::sync_cycle() const { return sync_cycle_; }
  inline SyncItem::TimePoint SyncItem::last_sync() const { return last_sync_; }

} // namespace AFS_Core

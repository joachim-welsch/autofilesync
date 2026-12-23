/*
 * Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of Utilities, the general-purpose helpers of AutoFileSync.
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
#include <concepts>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include <fstream>
export module utilities.logging;
export import utilities.log_email;

export namespace Utilities {

enum class LogLevel { Debug, Info, Warning, Error, FatalError, None };
enum class LogOrigin : char {
  Gui = 'G',
  Daemon = 'D'
}; // [Logging.md#LogOrigin]

std::wstring get_default_log_file_path();

struct LogMessage { // [Logging.md#collected_]
  LogLevel level;
  std::string text;
};

class LogContext { // [Logging.md#LogContext]
  std::string previous_;

public:
  struct Text { // [Logging.md#LogContext-handed-on]
    std::string formatted;
  };
  static Text of_thread();
  explicit LogContext(const Text &text);
  explicit LogContext(const std::wstring &name);
  ~LogContext();
  LogContext(const LogContext &) = delete;
  LogContext &operator=(const LogContext &) = delete;
};

class Logging {
  using LoggingPtr = std::unique_ptr<Logging>;
  struct Repetition {
    std::chrono::steady_clock::time_point written;
    unsigned suppressed = 0;
  };

  static LoggingPtr instance_;
  static std::once_flag init_instance_flag_;
  mutable std::mutex mutex_;
  LogLevel level_ = LogLevel::Info;
  LogOrigin origin_ = LogOrigin::Gui;
  std::wstring file_path_name_ = get_default_log_file_path();
#ifdef WIN32
  std::wstring editor_path_name_ = L"C:\\windows\\notepad";
#elif defined(_MACOS)
  std::wstring editor_path_name_ = L"/System/Applications/TextEdit.app";
#else
  std::wstring editor_path_name_ = L"/usr/bin/nautilus";
#endif
  uint16_t retention_days_ = 7;
  std::string last_notified_;
  std::chrono::steady_clock::time_point last_notify_time_{};
  struct FileClose {
    void operator()(FILE *file) const { std::fclose(file); }
  };
  std::unique_ptr<FILE, FileClose> fos_; // [Logging.md#fos_]

  std::map<std::string, Repetition> repetitions_; // [Logging.md#repetitions_]
  bool collecting_ = false;                       // [Logging.md#collected_]
  std::vector<LogMessage> collected_;
  LogEmail email_;

  static void init_singleton();
  Logging() = default;
  Logging(const Logging &) = delete;
  Logging &operator=(const Logging &) = delete;
  void write_head(std::ostream &os, LogLevel level);
  void write(LogLevel level, const std::ostringstream &os);
  void write_to_file(LogLevel level, std::string line);
  void collect(LogLevel level, const std::string &line);
  [[nodiscard]] bool
  report_again(std::string &line); // caller must already hold mutex_
  void forget_expired_repetitions(std::chrono::steady_clock::time_point
                                      now); // caller must already hold mutex_
  void notify_fatal(const std::string &log_line);
  [[nodiscard]] bool notify_again(const std::string &message);
  bool file_open() const
  {
    return fos_ != nullptr;
  } // caller must already hold mutex_
  void open_file_locked();     // caller must already hold mutex_
  bool file_replaced() const;  // caller must already hold mutex_
  void follow_replaced_file(); // caller must already hold mutex_
public:
  virtual ~Logging();
  static Logging &instance();
  static void shutdown() { instance_.reset(); }
  LogLevel get_log_level();
  bool should_log(LogLevel level);
  void close_file();
  void open_file();
  void erase_file();
  std::wstring get_log_file_path_name();
  std::wstring get_editor_path_name();
  std::string log_level_str(LogLevel);
  LogLevel get_from_string(const std::wstring_view &ll);
  void set_log_file_path_name(const std::wstring &);
  void set_editor_path_name(const std::wstring &);
  void set_log_level(LogLevel level);
  LogOrigin origin() const
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return origin_;
  }
  void origin(LogOrigin origin)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    origin_ = origin;
  }
  uint16_t retention_days() const
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return retention_days_;
  }
  void retention_days(uint16_t days)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    retention_days_ = days;
  }
  const LogEmail &email() const { return email_; }
  LogEmail &email() { return email_; }
  void collect_messages(bool on); // [Logging.md#collected_]
  std::vector<LogMessage> take_collected_messages();
  template <class... Values>
  void log(LogLevel level, const std::string &msg,
           const Values &...values) // [Logging.md#log]
  {
    if (should_log(level))
      write_line(level, (msg + ... + shown(values)));
  }
  template <class... Texts>
  void log(LogLevel level, const std::wstring &msg, const Texts &...texts)
  {
    if (should_log(level))
      write_line(level, (shown(msg) + ... + (' ' + shown(texts))));
  }

private:
  static const std::string &shown(const std::string &text) { return text; }
  static std::string shown(const std::wstring &text);
  static std::string shown(std::same_as<bool> auto flag)
  {
    return flag ? "true" : "false";
  }
  static std::string shown(std::chrono::steady_clock::time_point time);
  void write_line(LogLevel level, const std::string &text);
};

template <class... Args> void log_at(LogLevel level, Args &&...args)
{
  Logging::instance().log(level, std::forward<Args>(args)...);
}
template <class... Args> void log_debug(Args &&...args)
{
  log_at(LogLevel::Debug, std::forward<Args>(args)...);
}
template <class... Args> void log_info(Args &&...args)
{
  log_at(LogLevel::Info, std::forward<Args>(args)...);
}
template <class... Args> void log_warning(Args &&...args)
{
  log_at(LogLevel::Warning, std::forward<Args>(args)...);
}
template <class... Args> void log_error(Args &&...args)
{
  log_at(LogLevel::Error, std::forward<Args>(args)...);
}
template <class... Args> void log_fatal(Args &&...args)
{
  log_at(LogLevel::FatalError, std::forward<Args>(args)...);
}

} // namespace Utilities

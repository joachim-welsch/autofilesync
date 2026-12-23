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
#include <tuple>
#include "AfsCommon.h"
#include <map>
#include <string_view>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
module afs_core.item_status;
import afs_core.config;
import utilities.logging;
import utilities.translation;
import utilities.str_util;
import utilities.file_name;
import utilities.filesystem_util;

namespace AFS_Core {

namespace item_status {

namespace fs = std::filesystem;
using std::wstring;
using std::wstring_view;
using translation::translate;

namespace {
constexpr wstring_view MAGIC = L"autofilesync-item-status 1";
constexpr wchar_t DEFAULT_FILE_NAME[] = L"status";
constexpr wchar_t EXTENSION[] = L".status";
constexpr wchar_t SOURCE_KEY[] = L"source";
constexpr wchar_t TARGET_KEY[] = L"target";
constexpr wchar_t LAST_PASS_KEY[] = L"last_pass";
constexpr wchar_t LAST_SUCCESS_KEY[] = L"last_success";
constexpr wchar_t REACHABLE_KEY[] = L"reachable";
constexpr wchar_t ERRORS_KEY[] = L"errors";
constexpr wchar_t FIRST_ERROR_KEY[] = L"first_error";
constexpr std::chrono::hours DAYS_FROM{48}; // [ItemStatus.md#age]
using Fields = std::map<wstring, wstring>;

wstring escaped(wstring_view raw) // [ItemStatus.md#line-format]
{
  wstring text;
  for (wchar_t c : raw)
    switch (c) {
    case L'\\':
      text += L"\\\\";
      break;
    case L'\n':
      text += L"\\n";
      break;
    case L'\r':
      text += L"\\r";
      break;
    default:
      text += c;
    }
  return text;
}

wstring unescaped(wstring_view text)
{
  wstring raw;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] != L'\\' || i + 1 == text.size()) {
      raw += text[i];
      continue;
    }
    const wchar_t c = text[++i];
    raw += c == L'n' ? L'\n' : c == L'r' ? L'\r' : c;
  }
  return raw;
}

wstring line(wstring_view key, wstring_view value)
{
  return wstring(key) + L'\t' + escaped(value) + L'\n';
}

wstring seconds_text(Time time)
{
  return std::to_wstring(time.time_since_epoch().count());
}

Time time_of(const wstring &seconds)
{
  return Time(std::chrono::seconds(std::stoll(seconds)));
}

wstring text_of(const ItemStatus &status)
{
  wstring text = wstring(MAGIC) + L'\n' + line(SOURCE_KEY, status.source) +
                 line(TARGET_KEY, status.target) +
                 line(LAST_PASS_KEY, seconds_text(status.last_pass)) +
                 line(REACHABLE_KEY, status.reachable ? L"1" : L"0") +
                 line(ERRORS_KEY, std::to_wstring(status.errors)) +
                 line(FIRST_ERROR_KEY, status.first_error);
  if (status.last_success)
    text += line(LAST_SUCCESS_KEY, seconds_text(*status.last_success));
  return text;
}

Fields fields_of(wstring_view text) // [ItemStatus.md#line-format]
{
  Fields fields;
  for (std::size_t begin = text.find(L'\n');
       begin != wstring_view::npos && begin + 1 < text.size();) {
    const std::size_t end = text.find(L'\n', ++begin);
    const wstring_view row =
        text.substr(begin, end == wstring_view::npos ? end : end - begin);
    if (const std::size_t tab = row.find(L'\t'); tab != wstring_view::npos)
      fields[wstring(row.substr(0, tab))] = unescaped(row.substr(tab + 1));
    begin = end;
  }
  return fields;
}

ItemStatus status_of(const wstring &text)
{
  if (!text.starts_with(MAGIC))
    throw std::runtime_error("not an item status");
  const Fields fields = fields_of(text);
  ItemStatus status{fields.at(SOURCE_KEY),
                    fields.at(TARGET_KEY),
                    time_of(fields.at(LAST_PASS_KEY)),
                    std::nullopt,
                    fields.at(REACHABLE_KEY) == L"1",
                    std::stoull(fields.at(ERRORS_KEY)),
                    fields.at(FIRST_ERROR_KEY)};
  if (const auto success = fields.find(LAST_SUCCESS_KEY);
      success != fields.end())
    status.last_success = time_of(success->second);
  return status;
}

bool same_outcome(const ItemStatus &a, const ItemStatus &b)
{
  return a.reachable == b.reachable && a.errors == b.errors &&
         a.first_error == b.first_error;
}

wstring age(Time then, Time now) // [ItemStatus.md#age]
{
  using namespace std::chrono;
  const seconds elapsed = now - then;
  if (elapsed < minutes(1))
    return translate("age_now");
  if (elapsed < hours(1))
    return translate(
        "age_minutes",
        {std::to_wstring(duration_cast<minutes>(elapsed).count())});
  if (elapsed < DAYS_FROM)
    return translate("age_hours",
                     {std::to_wstring(duration_cast<hours>(elapsed).count())});
  return translate("age_days",
                   {std::to_wstring(duration_cast<days>(elapsed).count())});
}

wstring unreachable_text(const ItemStatus &status, Time now)
{
  return status.last_success ? translate("item_status_unreachable",
                                         {age(*status.last_success, now)})
                             : translate("item_status_unreachable_never");
}

wstring errors_text(const ItemStatus &status, Time now)
{
  const wstring count = std::to_wstring(status.errors);
  return status.last_success ? translate("item_status_errors",
                                         {count, age(*status.last_success, now),
                                          status.first_error})
                             : translate("item_status_errors_never",
                                         {count, status.first_error});
}
} // namespace

Time current_time()
{
  return std::chrono::floor<std::chrono::seconds>(
      std::chrono::system_clock::now());
}

fs::path directory() // [ItemStatus.md#directory]
{
#ifdef _TEST
  return fs::temp_directory_path() / L"autofilesync-test-status";
#else
  return fs::path(Config::get_root_pathname()).parent_path() / L"status";
#endif
}

fs::path file_path(const fs::path &directory,
                   const wstring &item_name) // [ItemStatus.md#file_path]
{
  const wstring name = file_name::sanitized(item_name);
  return directory /
         ((name.empty() ? wstring(DEFAULT_FILE_NAME) : name) + EXTENSION);
}

std::optional<ItemStatus> read(const fs::path &file) // [ItemStatus.md#read]
{
  std::error_code ec;
  if (!fs::exists(file, ec))
    return std::nullopt;
  try {
    return status_of(fsu::read_utf8_file(file));
  } catch (const std::exception &ex) {
    log_info(L"item status ignored, it cannot be read: " + file.wstring() +
             L" (" + util::string_to_wstring(ex.what()) + L")");
    return std::nullopt;
  }
}

bool write(const fs::path &file,
           const ItemStatus &status) // [ItemStatus.md#write]
{
  const fs::path tmp_file = file.wstring() + L".tmp";
  try {
    fs::create_directories(file.parent_path());
    fsu::write_utf8_file(tmp_file, text_of(status));
  } catch (const std::exception &ex) {
    log_info(L"item status not written: " + file.wstring() + L" (" +
             util::string_to_wstring(ex.what()) +
             L")"); // [ItemStatus.md#write]
    fsu::remove_file(tmp_file.wstring());
    return false;
  }
  return fsu::rename_file(tmp_file.wstring(), file.wstring());
}

std::optional<ItemStatus>
of(const SyncItem &item) // [ItemStatus.md#sides-must-match]
{
  std::optional<ItemStatus> status = read(file_path(directory(), item.name()));
  if (status &&
      (status->source != item.source() || status->target != item.target()))
    return std::nullopt;
  return status;
}

void record(const SyncItem &item, const LastRun &run,
            Time now) // [ItemStatus.md#record]
{
  const std::optional<ItemStatus> before = of(item);
  ItemStatus status{item.source(),
                    item.target(),
                    now,
                    before ? before->last_success : std::nullopt,
                    run.reachable,
                    run.errors,
                    run.first_error.substr(0, MAX_ERROR_CHARS)};
  if (status.succeeded())
    status.last_success = now;
  if (before && same_outcome(*before, status) &&
      now - before->last_pass <
          WRITE_INTERVAL) // [ItemStatus.md#WRITE_INTERVAL]
    return;
  std::ignore = write(file_path(directory(), item.name()), status);
}

void remove(const wstring &item_name)
{
  std::error_code ec;
  fs::remove(file_path(directory(), item_name), ec);
}

StatusKind kind(const SyncItem &item,
                const std::optional<ItemStatus> &status) // [ItemStatus.md#kind]
{
  if (!item.enabled())
    return StatusKind::Inactive;
  if (!status)
    return StatusKind::NeverRun;
  if (!status->reachable)
    return StatusKind::Unreachable;
  return status->errors > 0 ? StatusKind::Errors : StatusKind::Succeeded;
}

bool problem(StatusKind kind)
{
  return kind == StatusKind::Unreachable || kind == StatusKind::Errors;
}

wstring text(const SyncItem &item, const std::optional<ItemStatus> &status,
             Time now) // [ItemStatus.md#text]
{
  switch (kind(item, status)) {
  case StatusKind::Inactive:
    return translate("inactive");
  case StatusKind::NeverRun:
    return translate("item_status_never");
  case StatusKind::Succeeded:
    return translate("item_status_ok", {age(status->last_pass, now)});
  case StatusKind::Unreachable:
    return unreachable_text(*status, now);
  case StatusKind::Errors:
    return errors_text(*status, now);
  }
  return {};
}

} // namespace item_status

} // namespace AFS_Core

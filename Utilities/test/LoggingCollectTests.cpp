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
#include <gtest/gtest.h>
#include <UtilitiesConfig.h>
#include "ScopedLog.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
import utilities.logging;

using namespace AFS_Core;

namespace {

std::string file_content(const std::filesystem::path &path)
{
  std::ostringstream content;
  content << std::ifstream(path).rdbuf();
  return content.str();
}

class CollectingStopped { // [LoggingCollectTests.md#CollectingStopped]
public:
  ~CollectingStopped()
  {
    Logging::instance().collect_messages(false);
    Logging::instance().take_collected_messages();
  }
};

} // namespace

TEST(LoggingCollectTests, CollectsInfoAndAboveWithoutHeadWhileCollecting)
{
  const tu::ScopedLog log(std::filesystem::temp_directory_path() /
                              "afs_collect_test.log",
                          LogLevel::Info);
  const CollectingStopped stopped;
  Logging::instance().collect_messages(true);

  log_debug(L"nicht gesammelt");
  log_info(L"eine Information");
  log_warning(L"eine Warnung");
  log_error(L"ein Fehler");
  Logging::instance().collect_messages(false);
  log_error(L"nach dem Ende");

  const std::vector<LogMessage> messages =
      Logging::instance().take_collected_messages();
  ASSERT_EQ(messages.size(), 3u);
  EXPECT_EQ(messages[0].level, LogLevel::Info);
  EXPECT_EQ(messages[0].text, "eine Information");
  EXPECT_EQ(messages[1].level, LogLevel::Warning);
  EXPECT_EQ(messages[1].text, "eine Warnung");
  EXPECT_EQ(messages[2].level, LogLevel::Error);
  EXPECT_EQ(messages[2].text, "ein Fehler");
  EXPECT_TRUE(Logging::instance().take_collected_messages().empty())
      << "take() hat die Meldungen nicht entnommen.";
}

TEST(
    LoggingCollectTests,
    CollectsBelowTheLogLevelWithoutWritingThemToTheFile) // [LoggingCollectTests.md#below-the-level]
{
  const tu::ScopedLog log(std::filesystem::temp_directory_path() /
                              "afs_collect_level_test.log",
                          LogLevel::Error);
  const CollectingStopped stopped;
  Logging::instance().collect_messages(true);

  log_info(L"nur gesammelt");
  log_error(L"gesammelt und geschrieben");

  const std::vector<LogMessage> messages =
      Logging::instance().take_collected_messages();
  ASSERT_EQ(messages.size(), 2u);
  EXPECT_EQ(messages[0].text, "nur gesammelt");
  const std::string written = file_content(log.path());
  EXPECT_EQ(written.find("nur gesammelt"), std::string::npos)
      << "Die Info stand trotz Log-Level Error in der Datei:\n"
      << written;
  EXPECT_NE(written.find("gesammelt und geschrieben"), std::string::npos);
}

TEST(LoggingCollectTests, StartingAgainDropsTheEarlierMessages)
{
  const tu::ScopedLog log(std::filesystem::temp_directory_path() /
                              "afs_collect_restart_test.log",
                          LogLevel::Info);
  const CollectingStopped stopped;
  Logging::instance().collect_messages(true);
  log_error(L"alter Lauf");

  Logging::instance().collect_messages(true);
  log_error(L"neuer Lauf");

  const std::vector<LogMessage> messages =
      Logging::instance().take_collected_messages();
  ASSERT_EQ(messages.size(), 1u);
  EXPECT_EQ(messages[0].text, "neuer Lauf");
}

TEST(LoggingCollectTests, StopsAtTheCap) // [LoggingCollectTests.md#cap]
{
  const tu::ScopedLog log(std::filesystem::temp_directory_path() /
                              "afs_collect_cap_test.log",
                          LogLevel::Error);
  const CollectingStopped stopped;
  Logging::instance().collect_messages(true);

  for (int i = 0; i < 250; ++i)
    log_info(L"Zeile " + std::to_wstring(i));

  EXPECT_EQ(Logging::instance().take_collected_messages().size(), 200u);
}

TEST(
    LoggingContextTests,
    TheContextStandsInFrontOfTheTextOfItsThread) // [LoggingCollectTests.md#context]
{
  const tu::ScopedLog log(std::filesystem::temp_directory_path() /
                              "afs_context_test.log",
                          LogLevel::Info);
  const CollectingStopped stopped;
  Logging::instance().collect_messages(true);

  log_info(L"vorher");
  {
    const LogContext context(L"Fotos");
    log_info(L"mit Namen");
    std::thread([] { log_info(L"anderer Thread"); }).join();
    {
      const LogContext inner(L"Musik");
      log_info(L"innen");
    }
    log_info(L"wieder aussen");
  }
  log_info(L"nachher");

  const std::vector<LogMessage> messages =
      Logging::instance().take_collected_messages();
  ASSERT_EQ(messages.size(), 6u);
  EXPECT_EQ(messages[0].text, "vorher");
  EXPECT_EQ(messages[1].text, "[Fotos] mit Namen");
  EXPECT_EQ(messages[2].text, "anderer Thread");
  EXPECT_EQ(messages[3].text, "[Musik] innen");
  EXPECT_EQ(messages[4].text, "[Fotos] wieder aussen");
  EXPECT_EQ(messages[5].text, "nachher");
  const std::string written = file_content(log.path());
  EXPECT_NE(written.find("Info\t[Fotos] mit Namen\n"), std::string::npos)
      << written;
  EXPECT_NE(written.find("Info\tanderer Thread\n"), std::string::npos)
      << written;
}

TEST(
    LoggingContextTests,
    TheSameWarningOfAnotherContextIsNoRepetition) // [LoggingCollectTests.md#context-repetition]
{
  const tu::ScopedLog log(std::filesystem::temp_directory_path() /
                              "afs_context_repeat_test.log",
                          LogLevel::Info);
  for (const wchar_t *name : {L"Fotos", L"Musik", L"Fotos"}) {
    const LogContext context(name);
    log_warning(L"Ziel nicht erreichbar");
  }

  const std::string written = file_content(log.path());
  const auto count = [&written](const std::string &text) {
    std::size_t found = 0;
    for (auto at = written.find(text); at != std::string::npos;
         at = written.find(text, at + 1))
      ++found;
    return found;
  };
  EXPECT_EQ(count("[Fotos] Ziel nicht erreichbar"), 1u) << written;
  EXPECT_EQ(count("[Musik] Ziel nicht erreichbar"), 1u) << written;
}

TEST(LoggingCollectTests,
     ALineIsPutTogetherFromItsParts) // [LoggingCollectTests.md#parts]
{
  const tu::ScopedLog log(std::filesystem::temp_directory_path() /
                              "afs_collect_test.log",
                          LogLevel::Info);
  const CollectingStopped stopped;
  Logging::instance().collect_messages(true);
  const std::chrono::steady_clock::time_point minute{std::chrono::seconds(60)};

  log_info("allein");
  log_info("fertig: ", true);
  log_info("seit: ", minute);
  log_info("Datei ", std::string("a.txt"), " und ", "b.txt");
  log_info(L"Meldung", L"a.txt");
  log_info(L"Meldung", std::string("schmal"));
  log_info(L"eins", L"zwei", L"drei", L"vier");

  const std::vector<LogMessage> messages =
      Logging::instance().take_collected_messages();
  ASSERT_EQ(messages.size(), 7u);
  EXPECT_EQ(messages[0].text, "allein");
  EXPECT_EQ(messages[1].text, "fertig: true");
  EXPECT_EQ(messages[2].text, "seit: 60");
  EXPECT_EQ(messages[3].text, "Datei a.txt und b.txt")
      << "a text literal is a text, not a bool";
  EXPECT_EQ(messages[4].text, "Meldung a.txt");
  EXPECT_EQ(messages[5].text, "Meldung schmal");
  EXPECT_EQ(messages[6].text, "eins zwei drei vier");
}

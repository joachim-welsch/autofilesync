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
#include "AfsCommon.h"
#include <boost/property_tree/ptree.hpp>
#include <optional>
#include <string>
#include <vector>
import afs_core.peer_protocol;

using namespace AFS_Core;

namespace {

using Reason = Utilities::FilesystemUtil::FileInfoResult;
using boost::property_tree::ptree;
using std::string;

string name_sent_in_a_line(const string &name) // [PeerProtocolTests.md#line]
{
  const string line = "{\"name\":" + peer_protocol::json_string(name) + "}";
  EXPECT_EQ(line.find('\n'), string::npos) << line;
  const std::optional<ptree> read = peer_protocol::parse(line);
  return read ? read->get<string>("name", "<missing>") : "<not parsed>";
}

} // namespace

TEST(PeerProtocolTests,
     AFileNameWithAnyCharacterSurvivesALine) // [PeerProtocolTests.md#names]
{
  const std::vector<string> names = {"brief.txt",
                                     "sagt \"hallo\".txt",
                                     "back\\slash.txt",
                                     "zwei\nzeilen.txt",
                                     "wagen\rruecklauf",
                                     "tab\tstopp",
                                     "steuer\x01zeichen",
                                     "gr\xc3\xbc\xc3\x9f"
                                     "e.txt"};

  for (const string &name : names)
    EXPECT_EQ(name_sent_in_a_line(name), name);
}

TEST(
    PeerProtocolTests,
    SpecialCharactersAreWrittenTheWayJsonAsksFor) // [PeerProtocolTests.md#escapes]
{
  EXPECT_EQ(peer_protocol::json_string("a\"b\\c"), "\"a\\\"b\\\\c\"");
  EXPECT_EQ(peer_protocol::json_string("a\nb\rc\td"), "\"a\\nb\\rc\\td\"");
  EXPECT_EQ(peer_protocol::json_string("\x01\x1f"), "\"\\u0001\\u001f\"");
  EXPECT_EQ(peer_protocol::json_string(""), "\"\"");
}

TEST(PeerProtocolTests,
     EveryReasonWithANameComesBackAsItself) // [PeerProtocolTests.md#reasons]
{
  const std::vector<Reason> named = {
      Reason::FileNotExist,          Reason::DirectoryNotExist,
      Reason::PermissionDenied,      Reason::FileLocked,
      Reason::RemoteStorageFull,     Reason::ReadOnlyFilesystem,
      Reason::InvalidFileName,       Reason::PathTooLong,
      Reason::FileTooLarge,          Reason::DeviceError,
      Reason::CannotCreateDirectory, Reason::CannotSetFileAttributes,
      Reason::ErrorReadFileInfo,     Reason::ErrorWriteFileInfo};

  for (const Reason reason : named) {
    const string name = peer_protocol::reason_name(reason);
    EXPECT_NE(name, "failed");
    EXPECT_EQ(peer_protocol::reason_named(name), reason) << name;
  }
}

TEST(PeerProtocolTests,
     AFullDriveIsAlwaysTheOtherComputers) // [PeerProtocolTests.md#no-space]
{
  EXPECT_EQ(peer_protocol::reason_name(Reason::DiskFull), "no_space");
  EXPECT_EQ(peer_protocol::reason_named("no_space"), Reason::RemoteStorageFull);
}

TEST(
    PeerProtocolTests,
    AReasonWithoutANameOrFromANewerVersionIsUnknown) // [PeerProtocolTests.md#unknown]
{
  EXPECT_EQ(peer_protocol::reason_name(Reason::UnknownError), "failed");
  EXPECT_EQ(peer_protocol::reason_named("failed"), Reason::UnknownError);
  EXPECT_EQ(peer_protocol::reason_named("word_of_a_newer_version"),
            Reason::UnknownError);
  EXPECT_EQ(peer_protocol::reason_named(""), Reason::UnknownError);
}

TEST(
    PeerProtocolTests,
    ARefusalIsOneLineThatNamesReasonAndMessage) // [PeerProtocolTests.md#refusal]
{
  const string line = peer_protocol::refusal_line(
      Reason::PermissionDenied, "kein Zugriff auf \"briefe\"\nzweite Zeile");

  ASSERT_FALSE(line.empty());
  EXPECT_EQ(line.find('\n'), line.size() - 1) << line;
  const std::optional<ptree> read = peer_protocol::parse(line);
  ASSERT_TRUE(read.has_value()) << line;
  EXPECT_FALSE(read->get<bool>("ok", true));
  EXPECT_EQ(read->get<string>("reason", ""), "denied");
  EXPECT_EQ(read->get<string>("message", ""),
            "kein Zugriff auf \"briefe\"\nzweite Zeile");
}

TEST(PeerProtocolTests, ALineThatIsNoJsonIsNotRead)
{
  EXPECT_FALSE(peer_protocol::parse("kein json").has_value());
  EXPECT_FALSE(peer_protocol::parse("{\"name\":\"offen").has_value());
  EXPECT_FALSE(peer_protocol::parse("").has_value());
}

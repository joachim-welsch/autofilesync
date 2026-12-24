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
#include <tuple>
#include "AfsCommon.h"
#include <algorithm>
#include "ScopedDeleteMode.h"
#include "ScopedLog.h"
#include "SyncRunner.h"
#include "TestPaths.h"
#include <filesystem>
#include <fstream>
#include <thread>
#include <chrono>
#include <functional>
#ifndef _WIN32
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
import afs_core.cloud_store;
import afs_core.config;
import afs_core.device_identity;
import afs_core.http_client;
import afs_core.device_link;
import afs_core.device_pairing;
import afs_core.peer_client;
import afs_core.peer_server;
import afs_core.ssh_dir_inspector;
import afs_core.ssh_unreachable;
import afs_core.sync_item;
import afs_core.sync_state;
import afs_core.synchronize;
import utilities.file_time;
import utilities.str_util;

using namespace AFS_Core;
namespace fs = std::filesystem;

namespace {

const std::wstring ITEM_NAME = L"computer-item-test";

std::string read_file(const fs::path &path)
{
  std::ifstream in(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in),
                     std::istreambuf_iterator<char>());
}

std::time_t seconds_of(
    const fs::path &
        path) // [ComputerLinkTests.md#files] the protocol carries whole seconds
{
  return file_time::to_time_t(fs::last_write_time(path));
}

void write_file(const fs::path &path, const std::string &text)
{
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

class ComputerLinkTest
    : public ::testing::Test { // [ComputerLinkTests.md#ComputerLinkTest]
protected:
  fs::path dir_;
  std::unique_ptr<tu::ScopedLog> log_;
  std::string server_id_;
  std::string client_id_;

  void SetUp() override
  {
    const std::string test_name =
        testing::UnitTest::GetInstance()->current_test_info()->name();
    dir_ = fs::temp_directory_path() /
           ("autofilesync_computer_" + test_name + "_" +
            std::to_string(TestPaths::process_id()));
    fs::remove_all(dir_);
    fs::create_directories(dir_);
    log_ = std::make_unique<tu::ScopedLog>(dir_ / "test.log");
    Synchronize::
        start(); // [ComputerLinkTests.md#ComputerLinkTest] transfers ask whether the pass was stopped
    DeviceLink &link = DeviceLink::instance();
    ASSERT_TRUE(link.start(dir_ / "server", 0, 0));
    peer::use_identity_dir(dir_ / "client");
    peer::use_search({link.discovery_port(), {"127.0.0.1"}});
    server_id_ = computer_id(link.fingerprint());
    client_id_ = computer_id(
        DeviceIdentity::load_or_create(dir_ / "client")->fingerprint());
  }

  void TearDown() override
  {
    DeviceLink::instance().stop();
    for (const std::string &id : {server_id_, client_id_}) {
      Config::instance().remove_device(id);
      peer::forget(id);
    }
    Config::instance().erase_by_name(ITEM_NAME);
    peer::use_identity_dir({});
    peer::use_search({});
    log_.reset();
    fs::remove_all(dir_);
  }

  std::string code() const
  {
    return pairing_code(DeviceLink::instance().offer().token);
  }

  SshAccount paired()
  {
    EXPECT_EQ(peer::pair_with(code()).result, peer::PairResult::Paired);
    const auto account =
        Config::instance().find_ssh_account_by_name(server_id_);
    EXPECT_TRUE(account.has_value());
    return account.value_or(SshAccount());
  }

  std::string remote(const fs::path &local) const
  {
    return peer_server::remote_path(local);
  }

  std::wstring place(const fs::path &local) const
  {
    return util::string_to_wstring(server_id_ + ":" + remote(local));
  }
};

} // namespace

TEST_F(ComputerLinkTest,
       CodeIsEightCharactersWithoutLookAlikes) // [ComputerLinkTests.md#code]
{
  const std::string code = pairing_code("00443214c74254b635cf84653a56d7c5");
  EXPECT_EQ(code.size(), 8u);
  EXPECT_EQ(code.find_first_of("IO01"), std::string::npos) << code;
  EXPECT_EQ(pairing_code("00443214c7ffffffffffffffffffffff"), code)
      << "Only the first forty bits make the code.";
  EXPECT_EQ(normalized_code(" " + grouped_code(code).substr(0, 5) + " " +
                            grouped_code(code).substr(5) + "\n"),
            code);
  EXPECT_EQ(normalized_code("abcd-efgh"), "ABCDEFGH");
  EXPECT_EQ(grouped_code("ABCDEFGH"), "ABCD-EFGH");
}

TEST_F(ComputerLinkTest,
       ATokenThatIsNotHexadecimalHasNoCode) // [DevicePairing.md#pairing_code]
{
  EXPECT_EQ(pairing_code("00443214c"), "");
  EXPECT_EQ(pairing_code("zz443214c74254b635cf84653a56d7c5"), "");
  EXPECT_EQ(pairing_code("00443214cz4254b635cf84653a56d7c5"), "");
  EXPECT_EQ(pairing_code("-0443214c74254b635cf84653a56d7c5"), "");
}

TEST_F(
    ComputerLinkTest,
    ProofIsBoundToCodeRoleAndBothCertificates) // [ComputerLinkTests.md#proof]
{
  const std::string proof =
      pairing_proof("ABCDEFGH", PairingRole::Client, "aa", "bb");
  EXPECT_EQ(proof.size(), 64u);
  EXPECT_EQ(proof, pairing_proof("ABCDEFGH", PairingRole::Client, "aa", "bb"));
  EXPECT_NE(proof, pairing_proof("ABCDEFGJ", PairingRole::Client, "aa", "bb"));
  EXPECT_NE(proof, pairing_proof("ABCDEFGH", PairingRole::Server, "aa", "bb"));
  EXPECT_NE(proof, pairing_proof("ABCDEFGH", PairingRole::Client, "cc", "bb"))
      << "A man in the middle shows another certificate.";
  EXPECT_NE(proof, pairing_proof("ABCDEFGH", PairingRole::Client, "aa", "cc"));
  EXPECT_TRUE(pairing_proof("", PairingRole::Client, "aa", "bb").empty());
}

TEST_F(ComputerLinkTest,
       TypedCodePairsBothComputers) // [ComputerLinkTests.md#pair]
{
  const std::string typed = grouped_code(code());

  const peer::PairOutcome outcome = peer::pair_with(" " + typed + " ");

  ASSERT_EQ(outcome.result, peer::PairResult::Paired);
  ASSERT_TRUE(outcome.device.has_value());
  EXPECT_EQ(outcome.device->id, server_id_);
  EXPECT_TRUE(outcome.device->computer());
  EXPECT_EQ(outcome.device->address, "127.0.0.1");
  EXPECT_EQ(outcome.device->port, DeviceLink::instance().port());
  const auto there = Config::instance().find_device(server_id_);
  ASSERT_TRUE(there.has_value())
      << "The computer that typed the code must know the one that showed it.";
  EXPECT_EQ(there->cert_fingerprint, DeviceLink::instance().fingerprint());
  const auto here = Config::instance().find_device(client_id_);
  ASSERT_TRUE(here.has_value())
      << "The computer that showed the code must know the one that typed it.";
  EXPECT_TRUE(here->computer());
  EXPECT_EQ(here->name, pc_name());
  EXPECT_FALSE(DeviceLink::instance().pairing().open()) << "The code is spent.";
  const auto taken = DeviceLink::instance().take_paired();
  ASSERT_TRUE(taken.has_value());
  EXPECT_TRUE(taken->computer())
      << "The dialog that shows the code must learn that a computer paired.";
  EXPECT_EQ(taken->id, client_id_);
}

TEST_F(ComputerLinkTest,
       WrongCodeIsRefusedAndFiveCloseThePairing) // [ComputerLinkTests.md#pair]
{
  const std::string right = code();
  const std::string wrong =
      right.substr(0, 7) + (right.back() == 'A' ? 'B' : 'A');

  for (int i = 0; i < DevicePairing::FAILURE_LIMIT; ++i)
    EXPECT_EQ(peer::pair_with(wrong, "127.0.0.1", DeviceLink::instance().port())
                  .result,
              peer::PairResult::WrongCode)
        << i;

  EXPECT_FALSE(DeviceLink::instance().pairing().open());
  EXPECT_NE(peer::pair_with(right).result, peer::PairResult::Paired)
      << "After five wrong codes the right one is worthless.";
  EXPECT_FALSE(Config::instance().find_device(server_id_).has_value());
  EXPECT_FALSE(Config::instance().find_device(client_id_).has_value());
}

TEST_F(
    ComputerLinkTest,
    PairingAgainRenewsTheComputerInsteadOfAddingIt) // [ComputerLinkTests.md#pair-again]
{
  ASSERT_EQ(peer::pair_with(code()).result, peer::PairResult::Paired);

  const peer::PairOutcome again = peer::pair_with(code());

  ASSERT_EQ(again.result, peer::PairResult::Paired);
  EXPECT_EQ(again.device->id, server_id_);
  const auto known = Config::instance().find_device(server_id_);
  ASSERT_TRUE(known.has_value());
  EXPECT_EQ(known->port, DeviceLink::instance().port());
  EXPECT_TRUE(cloud_store::stat(
                  *Config::instance().find_ssh_account_by_name(server_id_),
                  remote(dir_))
                  .has_value())
      << "the renewed computer is asked like before";
}

#ifndef _WIN32
TEST_F(
    ComputerLinkTest,
    AnEntryWhoseNameHoldsASeparatorIsNotListed) // [ComputerLinkTests.md#entry-names]
{
  const SshAccount account = paired();
  const fs::path there = dir_ / "there";
  write_file(there / "gut.txt", "g");
  write_file(there / "nach\\oben.txt", "b");

  const auto entries = cloud_store::list(account, remote(there));

  ASSERT_EQ(entries.size(), 1u);
  EXPECT_EQ(entries[0].name, "gut.txt");
}
#endif

TEST_F(
    ComputerLinkTest,
    AStopEndsATransferBetweenComputersAndIsNoError) // [ComputerLinkTests.md#stopped]
{
  const SshAccount account = paired();
  const fs::path there = dir_ / "there";
  write_file(there / "fern.bin", std::string(400 * 1024, 'f'));
  write_file(dir_ / "hier.bin", std::string(400 * 1024, 'h'));
  const auto limit = Config::instance().settings().transfer_limit_kb();
  Config::instance().settings().transfer_limit_kb(10);
  const auto stopped = [](const std::function<CopyResult()> &transfer) {
    std::thread stopper([] {
      std::this_thread::sleep_for(std::chrono::milliseconds(400));
      Synchronize::stop();
    });
    const CopyResult result = transfer();
    stopper.join();
    Synchronize::start();
    return result;
  };

  const CopyResult down = stopped([&] {
    return cloud_store::download(account, remote(there / "fern.bin"),
                                 dir_ / "da.bin");
  });
  const CopyResult up = stopped([&] {
    return cloud_store::upload(dir_ / "hier.bin", account,
                               remote(there / "hoch.bin"));
  });

  Config::instance().settings().transfer_limit_kb(limit);
  EXPECT_EQ(down, CopyResult::Stopped);
  EXPECT_EQ(up, CopyResult::Stopped);
  EXPECT_FALSE(fs::exists(there / "hoch.bin"))
      << "half a file must not pass for the file";
  EXPECT_TRUE(
      cloud_store::stat(account, remote(there / "fern.bin")).has_value())
      << "the connection is usable after a stop";
}

TEST_F(ComputerLinkTest, NoOpenPairingIsNotFound) // [ComputerLinkTests.md#pair]
{
  EXPECT_EQ(peer::pair_with("ABCDEFGH").result, peer::PairResult::NotFound)
      << "A computer that shows no code must not answer the search.";
  EXPECT_EQ(
      peer::pair_with("ABCDEFGH", "127.0.0.1", DeviceLink::instance().port())
          .result,
      peer::PairResult::Closed);
}

TEST_F(
    ComputerLinkTest,
    AnAddressWithItsPortIsAskedThereAndNowhereElse) // [ComputerLinkTests.md#named-address]
{
  const std::string typed = code();
  const std::string port = std::to_string(DeviceLink::instance().port());

  EXPECT_EQ(peer::pair_with(typed, "127.0.0.1:1").result,
            peer::PairResult::NotFound)
      << "nobody listens there, and the search must not step in";
  EXPECT_FALSE(Config::instance().find_device(server_id_).has_value());

  const peer::PairOutcome outcome =
      peer::pair_with(typed, "127.0.0.1:" + port, 1);

  ASSERT_EQ(outcome.result, peer::PairResult::Paired);
  EXPECT_EQ(outcome.device->address, "127.0.0.1");
  EXPECT_EQ(outcome.device->port, DeviceLink::instance().port())
      << "the port written behind the address goes before the one of the field";
}

TEST_F(ComputerLinkTest,
       AComputerDoesNotPairWithItself) // [ComputerLinkTests.md#pair]
{
  const std::string typed = code();
  peer::use_identity_dir(dir_ / "server");

  EXPECT_EQ(peer::pair_with(typed).result, peer::PairResult::SameComputer);

  EXPECT_FALSE(Config::instance().find_device(server_id_).has_value());
}

TEST_F(
    ComputerLinkTest,
    PairedComputerRoundTripsThroughTheConfiguration) // [ComputerLinkTests.md#config]
{
  paired();
  const auto device = Config::instance().find_device(server_id_);
  ASSERT_TRUE(device.has_value());
  const auto account = Config::instance().find_ssh_account_by_name(server_id_);

  ASSERT_TRUE(account.has_value());
  EXPECT_TRUE(account->computer());
  EXPECT_TRUE(cloud_store::handles(*account));
}

TEST_F(ComputerLinkTest,
       FilesAreReadWrittenMovedAndRemoved) // [ComputerLinkTests.md#files]
{
  const SshAccount account = paired();
  const fs::path there = dir_ / "there";
  const fs::path local = dir_ / "local.bin";
  const std::string content(300000, 'x');
  write_file(local, content);
  fs::last_write_time(local,
                      fs::last_write_time(local) - std::chrono::hours(48));

  cloud_store::make_directory(account, remote(there / "deep" / "er"));
  EXPECT_EQ(
      cloud_store::upload(local, account, remote(there / "deep" / "file.bin")),
      CopyResult::OK);

  EXPECT_EQ(read_file(there / "deep" / "file.bin"), content);
  EXPECT_EQ(seconds_of(there / "deep" / "file.bin"), seconds_of(local))
      << "The copy must carry the time of the original.";
  EXPECT_FALSE(fs::exists(there / "deep" / "file.bin.afs-part"));
  const auto entry =
      cloud_store::stat(account, remote(there / "deep" / "file.bin"));
  ASSERT_TRUE(entry.has_value());
  EXPECT_EQ(entry->size, content.size());
  EXPECT_FALSE(entry->is_directory);
  EXPECT_FALSE(
      cloud_store::stat(account, remote(there / "missing")).has_value());
  const auto entries = cloud_store::list(account, remote(there / "deep"));
  ASSERT_EQ(entries.size(), 2u);
  EXPECT_EQ(std::ranges::count(entries, true, &webdav::Entry::is_directory), 1);
  cloud_store::move(account, remote(there / "deep" / "file.bin"),
                    remote(there / "moved.bin"));
  EXPECT_FALSE(fs::exists(there / "deep" / "file.bin"));
  const fs::path back = dir_ / "back.bin";
  EXPECT_EQ(cloud_store::download(account, remote(there / "moved.bin"), back),
            CopyResult::OK);
  EXPECT_EQ(read_file(back), content);
  EXPECT_EQ(seconds_of(back), seconds_of(local));
  cloud_store::remove(account, remote(there / "moved.bin"));
  cloud_store::remove(account, remote(there / "deep" / "er"));
  EXPECT_FALSE(fs::exists(there / "moved.bin"));
  EXPECT_FALSE(fs::exists(there / "deep" / "er"));
}

TEST_F(ComputerLinkTest,
       RefusalsNameTheirReason) // [ComputerLinkTests.md#refusals]
{
  const SshAccount account = paired();
  const fs::path there = dir_ / "there";
  write_file(there / "a.txt", "a");
  write_file(there / "b.txt", "b");
  write_file(there / "full" / "inside.txt", "i");

  try {
    cloud_store::list(account, remote(there / "missing"));
    ADD_FAILURE() << "A missing directory must not list as empty.";
  } catch (const RemoteFailure &e) {
    EXPECT_EQ(e.reason, fsu::FileInfoResult::DirectoryNotExist);
  }
  EXPECT_THROW(cloud_store::move(account, remote(there / "a.txt"),
                                 remote(there / "b.txt")),
               RemoteFailure)
      << "A move must not replace a file.";
  EXPECT_EQ(read_file(there / "b.txt"), "b");
  EXPECT_THROW(cloud_store::remove(account, remote(there / "full")),
               RemoteFailure)
      << "A directory with content must stay.";
  EXPECT_TRUE(fs::exists(there / "full" / "inside.txt"));
  EXPECT_THROW(std::ignore = cloud_store::download(
                   account, remote(there / "missing.txt"), dir_ / "never.txt"),
               RemoteFailure);
  EXPECT_THROW(cloud_store::stat(account, "relative/path"), RemoteFailure);
  EXPECT_THROW(cloud_store::stat(account, remote(there) + "/../there/a.txt"),
               RemoteFailure);
  EXPECT_TRUE(cloud_store::stat(account, remote(there / "a.txt")).has_value())
      << "The connection must survive refusals.";
}

#ifndef _WIN32
TEST_F(ComputerLinkTest,
       DirectoryLinksAreNotListed) // [ComputerLinkTests.md#links]
{
  const SshAccount account = paired();
  const fs::path there = dir_ / "there";
  write_file(there / "real" / "file.txt", "f");
  fs::create_directory_symlink(there / "real", there / "link-to-dir");
  fs::create_symlink(there / "real" / "file.txt", there / "link-to-file");
  fs::create_symlink(there / "nowhere", there / "dangling");

  const auto entries = cloud_store::list(account, remote(there));

  std::vector<std::string> names;
  for (const auto &entry : entries)
    names.push_back(entry.name);
  std::ranges::sort(names);
  EXPECT_EQ(names, (std::vector<std::string>{"link-to-file", "real"}))
      << "A link to a directory could lead in a circle; a dangling one has "
         "nothing to copy.";
}
#endif

TEST_F(ComputerLinkTest,
       TreeIsSynchronisedToAndFromTheComputer) // [ComputerLinkTests.md#sync]
{
  paired();
  const fs::path here = dir_ / "here";
  const fs::path there = dir_ / "there";
  const fs::path again = dir_ / "again";
  write_file(here / "one.txt", "one");
  write_file(here / "sub" / "two.txt", std::string(150000, '2'));
  write_file(here / "sub" / "Grüße.txt", "umlaut");
  fs::create_directories(there);
  fs::create_directories(again);
  const SyncItem to_computer(ITEM_NAME, SyncItemType::Tree, here.wstring(),
                             place(there), L"*");

  const std::size_t copied = tu::run_sync(to_computer);

  EXPECT_EQ(copied, 3u);
  EXPECT_EQ(read_file(there / "one.txt"), "one");
  EXPECT_EQ(read_file(there / "sub" / "two.txt"), std::string(150000, '2'));
  EXPECT_EQ(read_file(there / "sub" / "Grüße.txt"), "umlaut");
  EXPECT_EQ(tu::run_sync(to_computer), 0u)
      << "A second pass must find everything up to date.";
  const SyncItem from_computer(ITEM_NAME, SyncItemType::Tree, place(there),
                               again.wstring(), L"*");
  EXPECT_EQ(tu::run_sync(from_computer), 3u);
  EXPECT_EQ(read_file(again / "sub" / "two.txt"), std::string(150000, '2'));
  EXPECT_EQ(tu::run_sync(from_computer), 0u);
}

TEST_F(
    ComputerLinkTest,
    TwoWaySyncCarriesChangesAndDeletionsBothWays) // [ComputerLinkTests.md#two-way]
{
  paired();
  const fs::path here = dir_ / "here";
  const fs::path there = dir_ / "there";
  write_file(here / "local.txt", "from here");
  write_file(there / "remote.txt", "from there");
  SyncItem item(ITEM_NAME, SyncItemType::Tree, here.wstring(), place(there),
                L"*");
  item.two_way_sync(true);
  SyncState state(item.source(), item.target());

  tu::run_sync(item, state);

  EXPECT_EQ(read_file(there / "local.txt"), "from here");
  EXPECT_EQ(read_file(here / "remote.txt"), "from there");
  EXPECT_EQ(tu::run_sync(item, state), 0u)
      << "A settled pair was copied again.";
  const tu::ScopedDeleteMode permanent(DeleteMode::Permanent);
  fs::remove(here / "remote.txt");
  fs::remove(there / "local.txt");
  tu::run_sync(item, state);
  EXPECT_FALSE(fs::exists(there / "remote.txt"))
      << "The deletion here did not reach the other computer.";
  EXPECT_FALSE(fs::exists(here / "local.txt"))
      << "The deletion on the other computer did not come back.";
}

TEST_F(
    ComputerLinkTest,
    ReplacedVersionIsKeptOnTheOtherComputer) // [ComputerLinkTests.md#generations]
{
  paired();
  const fs::path here = dir_ / "here";
  const fs::path there = dir_ / "there";
  write_file(here / "report.txt", "old");
  fs::last_write_time(here / "report.txt",
                      fs::last_write_time(here / "report.txt") -
                          std::chrono::hours(10));
  fs::create_directories(there);
  SyncItem item(ITEM_NAME, SyncItemType::Tree, here.wstring(), place(there),
                L"*");
  item.father_son_principle(true);
  ASSERT_EQ(tu::run_sync(item), 1u);
  write_file(here / "report.txt", "newer");

  ASSERT_EQ(tu::run_sync(item), 1u);

  EXPECT_EQ(read_file(there / "report.txt"), "newer");
  EXPECT_EQ(read_file(there / "report.txt.bak.1"), "old")
      << "The generation principle must hold on the other computer too.";
}

TEST_F(ComputerLinkTest,
       AComputerThatMovedIsFoundAgain) // [ComputerLinkTests.md#search]
{
  const SshAccount account = paired();
  Device device = *Config::instance().find_device(server_id_);
  device.address = "127.0.0.1";
  device.port = 1;
  Config::instance().update_device(device);
  peer::forget(server_id_);
  write_file(dir_ / "there" / "a.txt", "a");

  EXPECT_TRUE(
      cloud_store::stat(account, remote(dir_ / "there" / "a.txt")).has_value())
      << "The search by fingerprint must find the new port.";
}

#ifndef _WIN32 // the computer behind the firewall is played with POSIX sockets
TEST_F(
    ComputerLinkTest,
    AnswerAFirewallKeepsFromTheSearchArrivesAtTheLinksPort) // [ComputerLinkTests.md#firewall]
{
  const std::string shown = code();
  const int other = socket(AF_INET, SOCK_DGRAM, 0);
  timeval timeout{2, 0};
  setsockopt(other, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t length = sizeof address;
  ASSERT_EQ(bind(other, reinterpret_cast<sockaddr *>(&address), sizeof address),
            0);
  ASSERT_EQ(getsockname(other, reinterpret_cast<sockaddr *>(&address), &length),
            0);
  peer::use_search({ntohs(address.sin_port), {"127.0.0.1"}});
  std::string question;
  std::thread answering([&] {
    char buffer[256] = {};
    sockaddr_in asker{};
    socklen_t asker_length = sizeof asker;
    const auto n =
        recvfrom(other, buffer, sizeof buffer - 1, 0,
                 reinterpret_cast<sockaddr *>(&asker), &asker_length);
    question.assign(buffer, n > 0 ? static_cast<size_t>(n) : 0);
    asker.sin_port = htons(static_cast<uint16_t>(
        std::atoi(question.substr(question.rfind(' ') + 1).c_str())));
    const std::string answer = "AFS-PAIRING-HERE 1 " +
                               std::to_string(DeviceLink::instance().port()) +
                               " Other";
    sendto(other, answer.data(), answer.size(), 0,
           reinterpret_cast<sockaddr *>(&asker), sizeof asker);
  });

  const peer::PairOutcome outcome = peer::pair_with(shown);

  answering.join();
  close(other);
  EXPECT_EQ(question,
            "AFS-PAIRING 1 " +
                std::to_string(DeviceLink::instance().discovery_port()))
      << "The search must name the port its own firewall lets through.";
  EXPECT_EQ(outcome.result, peer::PairResult::Paired)
      << "An answer that reaches only the link's port must still be found.";
}

TEST_F(ComputerLinkTest,
       UnawaitedAnswersAreNotKept) // [ComputerLinkTests.md#firewall]
{
  DeviceLink &link = DeviceLink::instance();
  const auto begun = std::chrono::system_clock::now();
  const int s = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in to{};
  to.sin_family = AF_INET;
  to.sin_port = htons(link.discovery_port());
  to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  for (const std::string &answer :
       {std::string("AFS-PAIRING-HERE 1 1234 Stranger"),
        "AFS-HERE 1 " + std::string(64, '0') + " 1234"})
    sendto(s, answer.data(), answer.size(), 0,
           reinterpret_cast<sockaddr *>(&to), sizeof to);
  close(s);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));

  EXPECT_TRUE(link.discovery_answers(begun).empty())
      << "Without an open pairing or a paired computer nobody waits for an "
         "answer.";
}
#endif

TEST_F(ComputerLinkTest,
       AnotherCertificateIsNotTrusted) // [ComputerLinkTests.md#trust]
{
  const SshAccount account = paired();
  Device device = *Config::instance().find_device(server_id_);
  device.cert_fingerprint = std::string(64, 'a');
  Config::instance().update_device(device);
  peer::forget(server_id_);

  try {
    cloud_store::stat(account, remote(dir_));
    ADD_FAILURE()
        << "A computer that shows another certificate must not be used.";
  } catch (const SshUnreachable &e) {
    EXPECT_EQ(e.reason, fsu::FileInfoResult::ServerNotTrusted);
  }
}

TEST_F(
    ComputerLinkTest,
    AFailureOnThisSideLeavesTheConnectionUsable) // [ComputerLinkTests.md#local-failures]
{
  const SshAccount account = paired();
  const fs::path there = dir_ / "there";
  write_file(there / "a.txt", std::string(200000, 'a'));
  const auto reason_of = [](const auto &transfer) {
    try {
      std::ignore = transfer();
    } catch (const RemoteFailure &e) {
      return e.reason;
    }
    return fsu::FileInfoResult::OK;
  };

  EXPECT_EQ(reason_of([&] {
              return cloud_store::download(account, remote(there / "a.txt"),
                                           dir_ / "kein" / "ordner" / "a.txt");
            }),
            fsu::FileInfoResult::FileNotExist);
  EXPECT_EQ(reason_of([&] {
              return cloud_store::upload(dir_ / "fehlt.txt", account,
                                         remote(there / "fehlt.txt"));
            }),
            fsu::FileInfoResult::FileNotExist);

  EXPECT_FALSE(fs::exists(dir_ / "kein"));
  EXPECT_FALSE(fs::exists(there / "fehlt.txt"));
  EXPECT_FALSE(fs::exists(there / "fehlt.txt.afs-part"));
  EXPECT_EQ(
      cloud_store::download(account, remote(there / "a.txt"), dir_ / "a.txt"),
      CopyResult::OK);
  EXPECT_EQ(read_file(dir_ / "a.txt"), read_file(there / "a.txt"));
}

TEST_F(ComputerLinkTest,
       AComputerIsNotAskedForPartsOfAFile) // [ComputerLinkTests.md#no-ranges]
{
  const SshAccount account = paired();
  write_file(dir_ / "there" / "film.bin", "0123456789");
  write_file(dir_ / "teil.bin", "..........");
  std::fstream out(dir_ / "teil.bin",
                   std::ios::in | std::ios::out | std::ios::binary);

  EXPECT_FALSE(cloud_store::reads_ranges(account));
  EXPECT_THROW(std::ignore = cloud_store::download_range(
                   account, remote(dir_ / "there" / "film.bin"), out, 3, 4,
                   [](std::uint64_t) {}),
               http::RangeIgnored);

  out.close();
  EXPECT_EQ(read_file(dir_ / "teil.bin"), "..........");
}

TEST_F(ComputerLinkTest,
       TheOtherComputerTellsItsHomeDirectory) // [ComputerLinkTests.md#home]
{
  const SshAccount account = paired();

  const std::string home = peer::home(account);

  ASSERT_FALSE(home.empty());
  const auto entry = cloud_store::stat(account, home);
  ASSERT_TRUE(entry.has_value()) << home;
  EXPECT_TRUE(entry->is_directory);
  SshDirInspector dialog(account);
  EXPECT_EQ(dialog.get_home_dir(), home);
  write_file(dir_ / "there" / "a.txt", "a");
  const RemoteDirInfo listed = dialog.inspect_dir(remote(dir_ / "there"));
  EXPECT_TRUE(listed.error_message.empty()) << listed.error_message;
  ASSERT_EQ(listed.entries.size(), 1u);
  EXPECT_EQ(listed.entries[0].name, "a.txt");
  EXPECT_FALSE(
      dialog.inspect_dir(remote(dir_ / "fehlt")).error_message.empty());
}

TEST_F(ComputerLinkTest,
       AComputerThisSideForgotIsNotAskedAnyMore) // [ComputerLinkTests.md#trust]
{
  const SshAccount account = paired();
  write_file(dir_ / "there" / "a.txt", "a");
  ASSERT_TRUE(
      cloud_store::stat(account, remote(dir_ / "there" / "a.txt")).has_value());

  Config::instance().remove_device(server_id_);

  try {
    cloud_store::stat(account, remote(dir_ / "there" / "a.txt"));
    ADD_FAILURE() << "A computer that is no longer paired must not be asked.";
  } catch (const SshUnreachable &e) {
    EXPECT_EQ(e.reason, fsu::FileInfoResult::AuthenticationFailed);
    EXPECT_NE(std::string(e.what()).find(server_id_), std::string::npos);
  }
  EXPECT_THROW(std::ignore = peer::home(account), SshUnreachable);
}

#ifndef _WIN32
TEST_F(
    ComputerLinkTest,
    WhatTheOtherComputerMayNotDoIsRefusedWithItsReason) // [ComputerLinkTests.md#permissions]
{
  if (geteuid() == 0)
    GTEST_SKIP() << "root is refused nothing";
  const SshAccount account = paired();
  const fs::path locked = dir_ / "there" / "zu";
  write_file(locked / "a.txt", "a");
  write_file(locked / "geheim.txt", "g");
  write_file(dir_ / "local.txt", "neu");
  fs::permissions(locked / "geheim.txt", fs::perms::none);
  fs::permissions(locked, fs::perms::owner_read | fs::perms::owner_exec);
  const auto refused = [](const auto &request) {
    try {
      request();
    } catch (const RemoteFailure &e) {
      return e.reason == fsu::FileInfoResult::PermissionDenied;
    }
    return false;
  };

  EXPECT_TRUE(refused(
      [&] { cloud_store::make_directory(account, remote(locked / "neu")); }));
  EXPECT_TRUE(refused([&] {
    std::ignore = cloud_store::upload(dir_ / "local.txt", account,
                                      remote(locked / "neu.txt"));
  }));
  EXPECT_TRUE(refused([&] {
    cloud_store::move(account, remote(locked / "a.txt"),
                      remote(locked / "b.txt"));
  }));
  EXPECT_TRUE(
      refused([&] { cloud_store::remove(account, remote(locked / "a.txt")); }));
  EXPECT_TRUE(refused([&] {
    std::ignore = cloud_store::download(account, remote(locked / "geheim.txt"),
                                        dir_ / "geheim.txt");
  }));
  fs::permissions(locked, fs::perms::none);
  EXPECT_TRUE(refused([&] { cloud_store::list(account, remote(locked)); }));
  EXPECT_TRUE(
      refused([&] { cloud_store::stat(account, remote(locked / "a.txt")); }));

  fs::permissions(locked, fs::perms::owner_all);
  EXPECT_EQ(read_file(locked / "a.txt"), "a");
  EXPECT_FALSE(fs::exists(locked / "neu"));
  EXPECT_FALSE(fs::exists(locked / "neu.txt"));
  EXPECT_FALSE(fs::exists(locked / "b.txt"));
  EXPECT_EQ(cloud_store::list(account, remote(locked)).size(), 2u)
      << "The connection must survive refusals.";
}
#endif

TEST_F(ComputerLinkTest,
       UnpairedComputerIsRefused) // [ComputerLinkTests.md#trust]
{
  const SshAccount account = paired();
  write_file(dir_ / "there" / "a.txt", "a");
  ASSERT_TRUE(
      cloud_store::stat(account, remote(dir_ / "there" / "a.txt")).has_value());

  Config::instance().remove_device(client_id_);

  EXPECT_THROW(cloud_store::stat(account, remote(dir_ / "there" / "a.txt")),
               SshUnreachable)
      << "Unpairing on the serving side must end the open connection and "
         "refuse a new one.";
}

TEST_F(ComputerLinkTest,
       AStoppedComputerIsUnreachableAndComesBack) // [ComputerLinkTests.md#away]
{
  const SshAccount account = paired();
  write_file(dir_ / "there" / "a.txt", "a");
  ASSERT_TRUE(
      cloud_store::stat(account, remote(dir_ / "there" / "a.txt")).has_value());
  const uint16_t port = DeviceLink::instance().port();
  DeviceLink::instance().stop();

  EXPECT_THROW(cloud_store::stat(account, remote(dir_ / "there" / "a.txt")),
               SshUnreachable);

  ASSERT_TRUE(DeviceLink::instance().start(dir_ / "server", port, 0));
  peer::use_search({DeviceLink::instance().discovery_port(), {"127.0.0.1"}});
  peer::note_address(server_id_, "127.0.0.1", DeviceLink::instance().port());
  EXPECT_TRUE(
      cloud_store::stat(account, remote(dir_ / "there" / "a.txt")).has_value());
}

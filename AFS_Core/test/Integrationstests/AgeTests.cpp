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
#include "FileUtil.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <sstream>
#include <streambuf>
#include <string>
import afs_core.age;

using namespace AFS_Core;

namespace {

namespace fs = std::filesystem;
using std::string;

string patterned(std::size_t size) // [AgeTests.md#patterned]
{
  string text(size, '\0');
  for (std::size_t i = 0; i < size; ++i)
    text[i] = static_cast<char>((i * 131 + i / 7) & 0xff);
  return text;
}

struct Keys {
  string identity = *age::generate_identity();
  string recipient = *age::recipient_of(identity);
};

string encrypted_with(const string &recipient, const string &plain)
{
  std::istringstream in(plain);
  std::ostringstream out;
  EXPECT_EQ(age::encrypt(in, out, recipient), age::Result::OK);
  return out.str();
}

age::Result decrypt_to(string &plain, const string &identity, const string &box)
{
  std::istringstream in(box);
  std::ostringstream out;
  const age::Result result = age::decrypt(in, out, identity);
  plain = out.str();
  return result;
}

string read_file(const fs::path &file)
{
  return (std::ostringstream() << std::ifstream(file, std::ios::binary).rdbuf())
      .str();
}

void write_file(const fs::path &file, const string &content)
{
  std::ofstream(file, std::ios::binary) << content;
}

bool age_tool_installed() // [AgeTests.md#age-tool]
{
#ifdef _WIN32
  return std::system("where age >NUL 2>&1") == 0;
#else
  return std::system("command -v age >/dev/null 2>&1") == 0;
#endif
}

} // namespace

TEST(AgeTests,
     AnIdentityAndItsRecipientHaveTheFormOfTheAgeTool) // [AgeTests.md#key-form]
{
  const Keys keys;

  EXPECT_TRUE(keys.identity.starts_with("AGE-SECRET-KEY-1")) << keys.identity;
  EXPECT_EQ(keys.identity.size(), 74u);
  EXPECT_TRUE(keys.recipient.starts_with("age1")) << keys.recipient;
  EXPECT_EQ(keys.recipient.size(), 62u);
  EXPECT_TRUE(age::valid_recipient(keys.recipient));
  EXPECT_EQ(age::recipient_of(keys.identity), keys.recipient)
      << "the same identity always has the same recipient";
  EXPECT_NE(*age::generate_identity(), keys.identity);
}

TEST(AgeTests, AMistypedKeyIsRefused) // [AgeTests.md#mistyped]
{
  const Keys keys;
  string wrong_letter = keys.identity;
  wrong_letter.back() = wrong_letter.back() == 'Q' ? 'P' : 'Q';
  string mixed_case = keys.identity;
  mixed_case[20] = static_cast<char>(
      std::tolower(static_cast<unsigned char>(mixed_case[20])));

  EXPECT_FALSE(age::recipient_of(wrong_letter).has_value());
  EXPECT_FALSE(age::recipient_of(keys.identity.substr(0, 60)).has_value());
  EXPECT_FALSE(age::recipient_of(keys.recipient).has_value())
      << "a recipient is no identity";
  EXPECT_FALSE(age::recipient_of("").has_value());
  EXPECT_FALSE(age::valid_recipient(keys.identity));
  EXPECT_FALSE(age::valid_recipient(keys.recipient + "q"));
  EXPECT_TRUE(age::recipient_of(mixed_case).has_value() ==
              (mixed_case == keys.identity))
      << "mixed case is refused unless the letter was a digit";
}

TEST(
    AgeTests,
    EverySizeAroundAChunkBorderComesBackAndHasTheForetoldSize) // [AgeTests.md#sizes]
{
  const Keys keys;
  for (const std::size_t size :
       {std::size_t(0), std::size_t(1), age::CHUNK_BYTES - 1, age::CHUNK_BYTES,
        age::CHUNK_BYTES + 1, 3 * age::CHUNK_BYTES,
        3 * age::CHUNK_BYTES + 17}) {
    const string plain = patterned(size);
    const string box = encrypted_with(keys.recipient, plain);
    string back;

    EXPECT_EQ(box.size(), age::encrypted_size(size)) << size;
    EXPECT_EQ(decrypt_to(back, keys.identity, box), age::Result::OK) << size;
    EXPECT_TRUE(back == plain) << size;
  }
}

TEST(AgeTests, TheFileStartsLikeAnAgeFileAndNeverTwiceTheSame)
{
  const Keys keys;
  const string box = encrypted_with(keys.recipient, "geheim");
  std::istringstream encrypted(box);
  std::istringstream plain("geheim, aber im Klartext und lang genug");

  EXPECT_TRUE(box.starts_with("age-encryption.org/v1\n-> X25519 "));
  EXPECT_EQ(box.find("geheim"), string::npos);
  EXPECT_NE(encrypted_with(keys.recipient, "geheim"), box);
  EXPECT_TRUE(age::encrypted(encrypted));
  EXPECT_FALSE(age::encrypted(plain));
}

TEST(AgeTests, AnotherKeyDoesNotOpenTheFile)
{
  const Keys keys, other;
  string back;

  EXPECT_EQ(decrypt_to(back, other.identity,
                       encrypted_with(keys.recipient, "geheim")),
            age::Result::WrongKey);
  EXPECT_TRUE(back.empty());
  EXPECT_EQ(decrypt_to(back, "kein Schluessel",
                       encrypted_with(keys.recipient, "geheim")),
            age::Result::WrongKey);
}

TEST(AgeTests, AFileThatIsNotEncryptedIsToldApart)
{
  const Keys keys;
  string back;

  EXPECT_EQ(decrypt_to(back, keys.identity,
                       "ein ganz normaler Text\nmit zwei Zeilen\n"),
            age::Result::NotEncrypted);
  EXPECT_EQ(decrypt_to(back, keys.identity, ""), age::Result::NotEncrypted);
  EXPECT_EQ(decrypt_to(back, keys.identity,
                       "age-encryption.org/v1\n-> X25519 abgeschnitten"),
            age::Result::NotEncrypted);
}

TEST(AgeTests, AChangedOrShortenedFileIsDamaged) // [AgeTests.md#damaged]
{
  const Keys keys;
  const string box =
      encrypted_with(keys.recipient, patterned(2 * age::CHUNK_BYTES + 5));
  constexpr std::size_t HEADER = 168;
  string back;
  const auto damaged = [&](string changed) {
    return decrypt_to(back, keys.identity, changed) == age::Result::Damaged;
  };
  string in_payload = box, in_mac = box, in_nonce = box;
  in_payload[box.size() / 2] ^= 1;
  in_mac[HEADER - 10] = in_mac[HEADER - 10] == 'A' ? 'B' : 'A';
  in_nonce[HEADER + 3] ^= 1;

  ASSERT_EQ(box.size(), age::encrypted_size(2 * age::CHUNK_BYTES + 5));
  EXPECT_EQ(box[HEADER - 1], '\n')
      << "the header of one recipient has 168 bytes";
  EXPECT_TRUE(damaged(in_payload));
  EXPECT_TRUE(damaged(in_mac));
  EXPECT_TRUE(damaged(in_nonce));
  EXPECT_TRUE(damaged(box.substr(0, box.size() - 1)));
  EXPECT_TRUE(damaged(box.substr(0, HEADER + 16 + age::CHUNK_BYTES + 16)))
      << "cut exactly after the first chunk";
  EXPECT_TRUE(damaged(box.substr(0, HEADER + 16))) << "no chunk at all";
  EXPECT_TRUE(damaged(box.substr(0, HEADER + 7)));
  EXPECT_TRUE(damaged(box + "x"));
}

TEST(AgeTests, AStopRequestEndsBothDirections)
{
  const Keys keys;
  const string plain = patterned(4 * age::CHUNK_BYTES);
  std::istringstream plain_in(plain);
  std::ostringstream box_out, plain_out;
  uint64_t seen = 0;
  const age::Progress stop_after_two = [&](uint64_t done) {
    return (seen = done) < 2 * age::CHUNK_BYTES;
  };

  EXPECT_EQ(age::encrypt(plain_in, box_out, keys.recipient, stop_after_two),
            age::Result::Stopped);
  EXPECT_EQ(seen, 2 * age::CHUNK_BYTES);
  std::istringstream box_in(encrypted_with(keys.recipient, plain));
  EXPECT_EQ(age::decrypt(box_in, plain_out, keys.identity, stop_after_two),
            age::Result::Stopped);
}

TEST(AgeTests, EncryptingForSomethingThatIsNoRecipientFails)
{
  std::istringstream in("geheim");
  std::ostringstream out;

  EXPECT_EQ(age::encrypt(in, out, "age1nichtgueltig"),
            age::Result::CryptoFailed);
  EXPECT_TRUE(out.str().empty());
}

namespace {

class BreakingSource : public std::streambuf { // [AgeTests.md#broken-streams]
  string served_;
  bool handed_out_ = false;

public:
  explicit BreakingSource(string served) : served_(std::move(served)) {}

protected:
  int_type underflow() override
  {
    if (handed_out_ || served_.empty())
      throw std::ios_base::failure("the source broke");
    handed_out_ = true;
    setg(served_.data(), served_.data(), served_.data() + served_.size());
    return traits_type::to_int_type(served_.front());
  }
};

class FullSink : public std::streambuf { // [AgeTests.md#broken-streams]
  std::size_t room_;

public:
  explicit FullSink(std::size_t room) : room_(room) {}

protected:
  std::streamsize xsputn(const char *, std::streamsize count) override
  {
    const std::size_t taken = std::min(room_, static_cast<std::size_t>(count));
    room_ -= taken;
    return static_cast<std::streamsize>(taken);
  }
  int_type overflow(int_type c) override
  {
    if (room_ == 0)
      return traits_type::eof();
    --room_;
    return traits_type::not_eof(c);
  }
};

constexpr std::size_t HEADER_AND_NONCE = 168 + 16;

age::Result encrypt_from(const string &served, const string &recipient)
{
  BreakingSource source(served);
  std::istream in(&source);
  std::ostringstream out;
  return age::encrypt(in, out, recipient);
}

age::Result decrypt_from(const string &served, const string &identity)
{
  BreakingSource source(served);
  std::istream in(&source);
  std::ostringstream out;
  return age::decrypt(in, out, identity);
}

age::Result encrypt_into(std::size_t room, const string &recipient)
{
  std::istringstream in("geheim");
  FullSink sink(room);
  std::ostream out(&sink);
  return age::encrypt(in, out, recipient);
}

} // namespace

TEST(AgeTests,
     ASourceThatBreaksIsAReadFailureAndNoDamage) // [AgeTests.md#broken-streams]
{
  const Keys keys;
  const string box = encrypted_with(keys.recipient, patterned(100));

  EXPECT_EQ(encrypt_from("", keys.recipient), age::Result::ReadFailed);
  EXPECT_EQ(encrypt_from("anfang", keys.recipient), age::Result::ReadFailed);
  EXPECT_EQ(decrypt_from("", keys.identity), age::Result::ReadFailed);
  EXPECT_EQ(decrypt_from(box.substr(0, 100), keys.identity),
            age::Result::ReadFailed)
      << "inside the header";
  EXPECT_EQ(decrypt_from(box.substr(0, 168 + 5), keys.identity),
            age::Result::ReadFailed)
      << "inside the payload nonce";
  EXPECT_EQ(decrypt_from(box.substr(0, HEADER_AND_NONCE), keys.identity),
            age::Result::ReadFailed)
      << "before the first chunk";
}

TEST(AgeTests,
     ATargetThatTakesNoMoreIsAWriteFailure) // [AgeTests.md#broken-streams]
{
  const Keys keys;
  std::istringstream box(encrypted_with(keys.recipient, "geheim"));
  FullSink full(0);
  std::ostream plain(&full);

  EXPECT_EQ(encrypt_into(0, keys.recipient), age::Result::WriteFailed);
  EXPECT_EQ(encrypt_into(168, keys.recipient), age::Result::WriteFailed)
      << "the header fits, the nonce does not";
  EXPECT_EQ(encrypt_into(HEADER_AND_NONCE, keys.recipient),
            age::Result::WriteFailed)
      << "header and nonce fit, the chunk does not";
  EXPECT_EQ(age::decrypt(box, plain, keys.identity), age::Result::WriteFailed);
}

TEST(AgeTests,
     AStanzaThatIsNotCanonicalBase64OpensNothing) // [AgeTests.md#stanza]
{
  const Keys keys;
  const string box = encrypted_with(keys.recipient, "geheim");
  constexpr std::size_t SHARE_END = 22 + 10 + 43, BODY_END = SHARE_END + 1 + 43;
  string padded = box, loose_bits = box, short_body = box;
  padded[SHARE_END - 1] = '=';
  loose_bits[SHARE_END - 1] = 'B';
  short_body.erase(BODY_END - 4, 4);
  string back;

  ASSERT_EQ(box[SHARE_END], '\n');
  ASSERT_EQ(box[BODY_END], '\n');
  EXPECT_EQ(decrypt_to(back, keys.identity, padded), age::Result::WrongKey);
  EXPECT_EQ(decrypt_to(back, keys.identity, loose_bits), age::Result::WrongKey);
  EXPECT_EQ(decrypt_to(back, keys.identity, short_body), age::Result::WrongKey);
  EXPECT_TRUE(back.empty());
}

TEST(AgeTests,
     TheAgeToolOpensOurFilesAndWeOpenItsFiles) // [AgeTests.md#age-tool]
{
  if (!age_tool_installed())
    GTEST_SKIP() << "the age tool is not installed";
  const fs::path dir = fs::temp_directory_path() / "autofilesync_age_tool_test";
  fs::remove_all(dir);
  fs::create_directories(dir);
  const Keys keys;
  const string plain = patterned(2 * age::CHUNK_BYTES + 123);
  write_file(dir / "key.txt", keys.identity + "\n");
  write_file(dir / "plain.bin", plain);
  write_file(dir / "ours.age", encrypted_with(keys.recipient, plain));
  const string quoted = "\"" + dir.string() + "\"";
  const string in_dir = "cd " + quoted + " && ";

  EXPECT_EQ(
      std::system(
          (in_dir + "age -d -i key.txt -o theirs.plain ours.age").c_str()),
      0);
  EXPECT_TRUE(read_file(dir / "theirs.plain") == plain);
  EXPECT_EQ(std::system((in_dir + "age -r " + keys.recipient +
                         " -o theirs.age plain.bin")
                            .c_str()),
            0);
  string back;
  EXPECT_EQ(decrypt_to(back, keys.identity, read_file(dir / "theirs.age")),
            age::Result::OK);
  EXPECT_TRUE(back == plain);
  EXPECT_EQ(read_file(dir / "theirs.age").size(),
            age::encrypted_size(plain.size()));
  fs::remove_all(dir);
}

TEST(AgeTests, SamplesForACrossCheck) // [AgeTests.md#samples]
{
  const char *named = std::getenv("AFS_AGE_SAMPLES");
  if (named == nullptr)
    GTEST_SKIP() << "AFS_AGE_SAMPLES names no directory";
  const fs::path dir(named);
  const Keys keys;
  if (!fs::exists(dir / "key.txt"))
    write_file(dir / "key.txt", keys.identity + "\n" + keys.recipient + "\n");
  std::ifstream key_file(dir / "key.txt");
  string identity, recipient;
  std::getline(key_file, identity);
  std::getline(key_file, recipient);
  ASSERT_EQ(age::recipient_of(identity), recipient);
  for (const std::size_t size : {std::size_t(0), std::size_t(5),
                                 age::CHUNK_BYTES, 2 * age::CHUNK_BYTES + 99})
    write_file(dir / ("ours_" + std::to_string(size) + ".age"),
               encrypted_with(recipient, patterned(size)));
  for (const fs::directory_entry &entry : fs::directory_iterator(dir)) {
    if (!entry.path().filename().string().starts_with("theirs_") ||
        entry.path().extension() != ".age")
      continue;
    string back;
    EXPECT_EQ(decrypt_to(back, identity, read_file(entry.path())),
              age::Result::OK)
        << entry.path();
    EXPECT_TRUE(back ==
                read_file(fs::path(entry.path()).replace_extension(".plain")))
        << entry.path();
  }
}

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
#include <filesystem>
#include <fstream>
#include <cstdlib>
import afs_core.password_crypto;
import afs_core.secret_blob;

using namespace AFS_Core;

namespace fs = std::filesystem;

namespace {

class PasswordCryptoTest : public ::testing::Test {
protected:
  fs::path test_dir_;
  fs::path key_file_;

  void SetUp() override
  {
    const std::string test_name =
        testing::UnitTest::GetInstance()->current_test_info()->name();
    test_dir_ =
        fs::temp_directory_path() /
        ("autofilesync_pwcrypto_" + test_name + "_" + std::to_string(getpid()));
    fs::remove_all(test_dir_);
    fs::create_directories(test_dir_);
    key_file_ = test_dir_ / "secret.key";
  }

  void TearDown() override { fs::remove_all(test_dir_); }

  std::string stored_key() const
  {
    std::ifstream in(key_file_, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
  }

  void store_key(const std::string &content) const
  {
    std::ofstream(key_file_, std::ios::binary) << content;
  }
};

constexpr size_t RAW_KEY_LENGTH = 32;

} // namespace

TEST_F(PasswordCryptoTest, RoundTripsPlaintext)
{
  const std::string plaintext = "correct horse battery staple";

  const std::string encrypted = passwordcrypto::encrypt(plaintext, key_file_);
  const auto decrypted = passwordcrypto::decrypt(encrypted, key_file_);

  ASSERT_TRUE(decrypted.has_value());
  EXPECT_EQ(*decrypted, plaintext);
}

TEST_F(PasswordCryptoTest, EncryptedValueDoesNotContainPlaintext)
{
  const std::string plaintext = "correct horse battery staple";

  const std::string encrypted = passwordcrypto::encrypt(plaintext, key_file_);

  EXPECT_EQ(encrypted.find(plaintext), std::string::npos);
}

TEST_F(PasswordCryptoTest, SameInputEncryptsDifferentlyEachTime)
{
  const std::string plaintext = "correct horse battery staple";

  const std::string first = passwordcrypto::encrypt(plaintext, key_file_);
  const std::string second = passwordcrypto::encrypt(plaintext, key_file_);

  EXPECT_NE(
      first,
      second); // a fresh random nonce per call is what makes GCM safe to reuse a key with
  EXPECT_EQ(passwordcrypto::decrypt(first, key_file_), plaintext);
  EXPECT_EQ(passwordcrypto::decrypt(second, key_file_), plaintext);
}

TEST_F(PasswordCryptoTest, RejectsTamperedCiphertext)
{
  std::string encrypted =
      passwordcrypto::encrypt("correct horse battery staple", key_file_);
  encrypted.back() = (encrypted.back() == 'A')
                         ? 'B'
                         : 'A'; // flip a base64 char near the auth tag

  const auto decrypted = passwordcrypto::decrypt(encrypted, key_file_);

  EXPECT_FALSE(decrypted.has_value());
}

TEST_F(
    PasswordCryptoTest,
    RejectsAMarkedValueTooShortToBeCiphertext) // [PasswordCryptoTests.md#RejectsAMarkedValueTooShortToBeCiphertext]
{
  EXPECT_FALSE(passwordcrypto::decrypt("$AES256GCM$", key_file_).has_value());
  EXPECT_FALSE(
      passwordcrypto::decrypt("$AES256GCM$QUJD", key_file_).has_value());
  EXPECT_FALSE(fs::exists(key_file_));
}

TEST_F(PasswordCryptoTest, RejectsCiphertextEncryptedWithADifferentKey)
{
  const fs::path other_key_file = test_dir_ / "other.key";
  const std::string encrypted =
      passwordcrypto::encrypt("correct horse battery staple", key_file_);

  const auto decrypted = passwordcrypto::decrypt(encrypted, other_key_file);

  EXPECT_FALSE(decrypted.has_value());
}

TEST_F(PasswordCryptoTest, TreatsUnmarkedStringAsLegacyPlaintext)
{
  const auto decrypted =
      passwordcrypto::decrypt("some-old-plaintext-password", key_file_);

  EXPECT_FALSE(decrypted.has_value());
}

TEST_F(PasswordCryptoTest, KeyFileIsCreatedWithOwnerOnlyPermissions)
{
  passwordcrypto::encrypt("correct horse battery staple", key_file_);

  ASSERT_TRUE(fs::exists(key_file_));
#ifdef _WIN32
  EXPECT_NE(stored_key().size(), RAW_KEY_LENGTH)
      << "Die Schlüsseldatei enthält den rohen Schlüssel."; // [PasswordCryptoTests.md#windows-has-no-posix-bits]
  EXPECT_FALSE(secretblob::outdated(stored_key()))
      << "Die Schlüsseldatei ist nicht für den Benutzer versiegelt.";
#else
  const auto perms = fs::status(key_file_).permissions();
  EXPECT_EQ(perms & fs::perms::group_all, fs::perms::none);
  EXPECT_EQ(perms & fs::perms::others_all, fs::perms::none);
#endif
}

TEST_F(PasswordCryptoTest, ReusesPersistedKeyAcrossCalls)
{
  const std::string encrypted =
      passwordcrypto::encrypt("correct horse battery staple", key_file_);
  ASSERT_TRUE(fs::exists(key_file_));

  const auto decrypted = passwordcrypto::decrypt(
      encrypted, key_file_); // [PasswordCryptoTests.md#decrypt-after-reload]

  EXPECT_EQ(decrypted, "correct horse battery staple");
}

TEST_F(
    PasswordCryptoTest,
    UnreadableKeyFileIsNotReplaced) // [PasswordCryptoTests.md#UnreadableKeyFileIsNotReplaced]
{
  store_key("damaged");

  EXPECT_TRUE(passwordcrypto::encrypt("correct horse battery staple", key_file_)
                  .empty())
      << "Ohne lesbaren Schlüssel wurde trotzdem verschlüsselt.";
  EXPECT_EQ(stored_key(), "damaged")
      << "Die unlesbare Schlüsseldatei wurde überschrieben.";
}

TEST_F(
    PasswordCryptoTest,
    KeyBecomesUsableAgainOnceTheFileIsReadable) // [PasswordCryptoTests.md#UnreadableKeyFileIsNotReplaced]
{
  const std::string key(RAW_KEY_LENGTH, 'k');
  store_key("damaged");
  ASSERT_TRUE(passwordcrypto::encrypt("secret", key_file_).empty());

  store_key(key);

  const std::string encrypted = passwordcrypto::encrypt("secret", key_file_);
  EXPECT_EQ(passwordcrypto::decrypt(encrypted, key_file_), "secret")
      << "Der Fehlschlag blieb über die lesbare Datei hinaus bestehen.";
}

TEST_F(
    PasswordCryptoTest,
    KeyFileOfAnOlderVersionKeepsItsKey) // [PasswordCryptoTests.md#KeyFileOfAnOlderVersionKeepsItsKey]
{
  const std::string key(RAW_KEY_LENGTH, 'k');
  store_key(key);

  passwordcrypto::encrypt("secret", key_file_);

  EXPECT_EQ(secretblob::unprotect(stored_key()), key)
      << "Die Schlüsseldatei der Vorversion trägt nicht mehr denselben "
         "Schlüssel.";
  EXPECT_FALSE(secretblob::outdated(stored_key()))
      << "Die Schlüsseldatei der Vorversion wurde nicht versiegelt.";
}

TEST(
    PasswordCryptoTests,
    RoundTripsWithinProcessEvenWhenKeyPersistenceFails) // [PasswordCryptoTests.md#RoundTripsWithinProcessEvenWhenKeyPersistenceFails]
{
  const fs::path blocker =
      fs::temp_directory_path() /
      ("afx_pwcrypto_blocker_" +
       std::to_string(getpid())); // [PasswordCryptoTests.md#blocked-key-parent]
  {
    std::ofstream(blocker) << "not a directory";
  }
  const fs::path key_file = blocker / "secret.key";

  const std::string plaintext = "s3cr3t-test-password";
  const std::string ciphertext = passwordcrypto::encrypt(plaintext, key_file);
  auto decrypted = passwordcrypto::decrypt(ciphertext, key_file);
  ASSERT_TRUE(decrypted.has_value());
  EXPECT_EQ(*decrypted, plaintext);

  const std::string ciphertext2 = passwordcrypto::encrypt(
      plaintext, key_file); // [PasswordCryptoTests.md#second-round-trip]
  auto decrypted2 = passwordcrypto::decrypt(ciphertext2, key_file);
  ASSERT_TRUE(decrypted2.has_value());
  EXPECT_EQ(*decrypted2, plaintext);

  fs::remove(blocker);
}

TEST(
    PasswordCryptoTests,
    IsEncryptedRecognisesOnlyTheMarker) // [PasswordCryptoTests.md#IsEncryptedRecognisesOnlyTheMarker]
{
  EXPECT_TRUE(passwordcrypto::is_encrypted("$AES256GCM$AAAA"));
  EXPECT_FALSE(passwordcrypto::is_encrypted("plaintext"));
  EXPECT_FALSE(passwordcrypto::is_encrypted(""));
  EXPECT_FALSE(passwordcrypto::is_encrypted("AES256GCM$AAAA"))
      << "ohne das fuehrende $ ist es ein Klartext, der zufaellig so beginnt";
}

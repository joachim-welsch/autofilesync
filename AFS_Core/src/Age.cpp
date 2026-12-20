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
#include "AfsCommon.h"
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/kdf.h>
#include <openssl/rand.h>
#include <algorithm>
#include <array>
#include <istream>
#include <memory>
#include <ostream>
#include <span>
#include <utility>
#include <string_view>
#include <vector>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
module afs_core.age;
import utilities.base64;

namespace AFS_Core {

namespace age {

namespace {
using Bytes = std::vector<uint8_t>;
using Key = std::array<uint8_t, 32>;
using std::string;
using std::string_view;

constexpr string_view VERSION_LINE = "age-encryption.org/v1\n";
constexpr string_view STANZA_PREFIX = "-> X25519 ";
constexpr string_view MAC_PREFIX = "---";
constexpr string_view X25519_INFO = "age-encryption.org/v1/X25519";
constexpr string_view RECIPIENT_HRP = "age";
constexpr string_view IDENTITY_HRP = "age-secret-key-";
constexpr string_view BECH32_CHARSET = "qpzry9x8gf2tvdw0s3jn54khce6mua7l";
constexpr std::size_t FILE_KEY_BYTES = 16;
constexpr std::size_t TAG_BYTES = 16;
constexpr std::size_t NONCE_BYTES = 12;
constexpr std::size_t PAYLOAD_NONCE_BYTES = 16;
constexpr std::size_t KEY_TEXT_CHARS = 43; // 32 bytes in unpadded base64
constexpr std::size_t HEADER_BYTES =
    VERSION_LINE.size() + STANZA_PREFIX.size() + KEY_TEXT_CHARS + 1 +
    KEY_TEXT_CHARS + 1 + MAC_PREFIX.size() + 1 + KEY_TEXT_CHARS +
    1;                                              // [Age.md#encrypted_size]
constexpr std::size_t MAX_HEADER_BYTES = 64 * 1024; // [Age.md#header-bound]
constexpr int BECH32_CHECKSUM_CHARS = 6;

struct ContextFree {
  void operator()(EVP_CIPHER_CTX *ctx) const { EVP_CIPHER_CTX_free(ctx); }
  void operator()(EVP_PKEY *key) const { EVP_PKEY_free(key); }
  void operator()(EVP_PKEY_CTX *ctx) const { EVP_PKEY_CTX_free(ctx); }
};
using CipherCtx = std::unique_ptr<EVP_CIPHER_CTX, ContextFree>;
using PKey = std::unique_ptr<EVP_PKEY, ContextFree>;
using PKeyCtx = std::unique_ptr<EVP_PKEY_CTX, ContextFree>;

uint32_t bech32_polymod(const std::vector<uint8_t> &values)
{
  static constexpr uint32_t GENERATORS[] = {0x3b6a57b2, 0x26508e6d, 0x1ea119fa,
                                            0x3d4233dd, 0x2a1462b3};
  uint32_t checksum = 1;
  for (uint8_t value : values) {
    const uint32_t top = checksum >> 25;
    checksum = ((checksum & 0x1ffffff) << 5) ^ value;
    for (int i = 0; i < 5; ++i)
      if ((top >> i) & 1)
        checksum ^= GENERATORS[i];
  }
  return checksum;
}

std::vector<uint8_t> bech32_expanded(string_view hrp)
{
  std::vector<uint8_t> values;
  for (char c : hrp)
    values.push_back(static_cast<uint8_t>(c) >> 5);
  values.push_back(0);
  for (char c : hrp)
    values.push_back(static_cast<uint8_t>(c) & 31);
  return values;
}

std::vector<uint8_t> regrouped(const std::vector<uint8_t> &data, int from_bits,
                               int to_bits, bool pad) // [Age.md#bech32]
{
  std::vector<uint8_t> out;
  uint32_t buffer = 0;
  int bits = 0;
  for (uint8_t value : data) {
    buffer = (buffer << from_bits) | value;
    bits += from_bits;
    while (bits >= to_bits)
      out.push_back((buffer >> (bits -= to_bits)) & ((1u << to_bits) - 1));
  }
  if (pad && bits > 0)
    out.push_back((buffer << (to_bits - bits)) & ((1u << to_bits) - 1));
  return out;
}

string bech32(string_view hrp, const Key &key)
{
  std::vector<uint8_t> data = regrouped({key.begin(), key.end()}, 8, 5, true);
  std::vector<uint8_t> values = bech32_expanded(hrp);
  values.insert(values.end(), data.begin(), data.end());
  values.resize(values.size() + BECH32_CHECKSUM_CHARS);
  const uint32_t checksum = bech32_polymod(values) ^ 1;
  for (int i = 0; i < BECH32_CHECKSUM_CHARS; ++i)
    data.push_back((checksum >> (5 * (BECH32_CHECKSUM_CHARS - 1 - i))) & 31);
  string text = string(hrp) + '1';
  for (uint8_t value : data)
    text += BECH32_CHARSET[value];
  return text;
}

string lower(string text)
{
  std::ranges::transform(text, text.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return text;
}

string upper(string text)
{
  std::ranges::transform(text, text.begin(), [](unsigned char c) {
    return static_cast<char>(std::toupper(c));
  });
  return text;
}

bool one_case(const string &text)
{
  return text == lower(text) || text == upper(text);
}

std::optional<Key> bech32_key(const string &given,
                              string_view hrp) // [Age.md#bech32]
{
  const string text = lower(given);
  if (!one_case(given) || !text.starts_with(string(hrp) + '1'))
    return std::nullopt;
  std::vector<uint8_t> data;
  for (char c : text.substr(hrp.size() + 1)) {
    const std::size_t value = BECH32_CHARSET.find(c);
    if (value == string_view::npos)
      return std::nullopt;
    data.push_back(static_cast<uint8_t>(value));
  }
  std::vector<uint8_t> values = bech32_expanded(hrp);
  values.insert(values.end(), data.begin(), data.end());
  if (data.size() < BECH32_CHECKSUM_CHARS || bech32_polymod(values) != 1)
    return std::nullopt;
  data.resize(data.size() - BECH32_CHECKSUM_CHARS);
  const std::vector<uint8_t> bytes = regrouped(data, 5, 8, false);
  Key key{};
  if (bytes.size() != key.size())
    return std::nullopt;
  std::ranges::copy(bytes, key.begin());
  return key;
}

string base64_text(const uint8_t *data, std::size_t size) // [Age.md#base64]
{
  return base64::encoded_unpadded(std::span<const unsigned char>(data, size));
}

std::optional<Bytes> base64_bytes(string_view text,
                                  std::size_t size) // [Age.md#base64]
{
  if (text.find('=') != string_view::npos)
    return std::nullopt;
  string padded(text);
  padded.append((4 - padded.size() % 4) % 4, '=');
  Bytes bytes = base64::decoded(padded);
  if (bytes.size() != size || base64_text(bytes.data(), bytes.size()) != text)
    return std::nullopt;
  return bytes;
}

bool random_bytes(uint8_t *data, std::size_t size)
{
  return RAND_bytes(data, static_cast<int>(size)) == 1;
}

std::optional<Key> public_key(const Key &secret)
{
  const PKey key(EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr,
                                              secret.data(), secret.size()));
  Key shown{};
  std::size_t size = shown.size();
  if (!key || EVP_PKEY_get_raw_public_key(key.get(), shown.data(), &size) != 1)
    return std::nullopt;
  return shown;
}

std::optional<Key>
shared_secret(const Key &secret,
              const Key &their_public) // [Age.md#shared_secret]
{
  const PKey mine(EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, nullptr,
                                               secret.data(), secret.size()));
  const PKey theirs(EVP_PKEY_new_raw_public_key(
      EVP_PKEY_X25519, nullptr, their_public.data(), their_public.size()));
  const PKeyCtx ctx(mine ? EVP_PKEY_CTX_new(mine.get(), nullptr) : nullptr);
  Key shared{};
  std::size_t size = shared.size();
  if (!ctx || !theirs || EVP_PKEY_derive_init(ctx.get()) != 1 ||
      EVP_PKEY_derive_set_peer(ctx.get(), theirs.get()) != 1 ||
      EVP_PKEY_derive(ctx.get(), shared.data(), &size) != 1 ||
      std::ranges::all_of(shared, [](uint8_t byte) { return byte == 0; }))
    return std::nullopt;
  return shared;
}

std::optional<Key> hkdf(const uint8_t *secret, std::size_t secret_size,
                        const Bytes &salt, string_view info)
{
  const PKeyCtx ctx(EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, nullptr));
  Key key{};
  std::size_t size = key.size();
  if (!ctx || EVP_PKEY_derive_init(ctx.get()) != 1 ||
      EVP_PKEY_CTX_set_hkdf_md(ctx.get(), EVP_sha256()) != 1 ||
      EVP_PKEY_CTX_set1_hkdf_key(ctx.get(), secret,
                                 static_cast<int>(secret_size)) != 1 ||
      (!salt.empty() &&
       EVP_PKEY_CTX_set1_hkdf_salt(ctx.get(), salt.data(),
                                   static_cast<int>(salt.size())) !=
           1) // [Age.md#empty-salt]
      || EVP_PKEY_CTX_add1_hkdf_info(
             ctx.get(), reinterpret_cast<const unsigned char *>(info.data()),
             static_cast<int>(info.size())) != 1 ||
      EVP_PKEY_derive(ctx.get(), key.data(), &size) != 1)
    return std::nullopt;
  return key;
}

std::optional<Bytes> sealed(const Key &key, const uint8_t *nonce,
                            const uint8_t *plain, std::size_t size)
{
  const CipherCtx ctx(EVP_CIPHER_CTX_new());
  Bytes out(size + TAG_BYTES);
  int written = 0, rest = 0;
  if (!ctx ||
      EVP_EncryptInit_ex(ctx.get(), EVP_chacha20_poly1305(), nullptr,
                         key.data(), nonce) != 1 ||
      EVP_EncryptUpdate(ctx.get(), out.data(), &written, plain,
                        static_cast<int>(size)) != 1 ||
      EVP_EncryptFinal_ex(ctx.get(), out.data() + written, &rest) != 1 ||
      EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_AEAD_GET_TAG, TAG_BYTES,
                          out.data() + size) != 1)
    return std::nullopt;
  return out;
}

std::optional<Bytes> opened(const Key &key, const uint8_t *nonce,
                            const uint8_t *box, std::size_t size)
{
  if (size < TAG_BYTES)
    return std::nullopt;
  const CipherCtx ctx(EVP_CIPHER_CTX_new());
  Bytes plain(size - TAG_BYTES);
  int written = 0, rest = 0;
  if (!ctx ||
      EVP_DecryptInit_ex(ctx.get(), EVP_chacha20_poly1305(), nullptr,
                         key.data(), nonce) != 1 ||
      EVP_DecryptUpdate(ctx.get(), plain.data(), &written, box,
                        static_cast<int>(plain.size())) != 1 ||
      EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_AEAD_SET_TAG, TAG_BYTES,
                          const_cast<uint8_t *>(box) + plain.size()) != 1 ||
      EVP_DecryptFinal_ex(ctx.get(), plain.data() + written, &rest) != 1)
    return std::nullopt;
  return plain;
}

std::optional<Key> wrap_key(const Key &shared, const Key &share,
                            const Key &recipient)
{
  Bytes salt(share.begin(), share.end());
  salt.insert(salt.end(), recipient.begin(), recipient.end());
  return hkdf(shared.data(), shared.size(), salt, X25519_INFO);
}

string header_mac(const Bytes &file_key,
                  const string &header) // [Age.md#header-mac]
{
  const std::optional<Key> key =
      hkdf(file_key.data(), file_key.size(), {}, "header");
  Key mac{};
  unsigned int size = 0;
  if (!key || HMAC(EVP_sha256(), key->data(), static_cast<int>(key->size()),
                   reinterpret_cast<const unsigned char *>(header.data()),
                   header.size(), mac.data(), &size) == nullptr)
    return {};
  return base64_text(mac.data(), mac.size());
}

std::optional<string> header_for(const Bytes &file_key, const Key &recipient)
{
  Key ephemeral{};
  if (!random_bytes(ephemeral.data(), ephemeral.size()))
    return std::nullopt;
  const std::optional<Key> share = public_key(ephemeral);
  const std::optional<Key> shared =
      share ? shared_secret(ephemeral, recipient) : std::nullopt;
  const std::optional<Key> key =
      shared ? wrap_key(*shared, *share, recipient) : std::nullopt;
  const uint8_t zero_nonce[NONCE_BYTES] = {};
  const std::optional<Bytes> body =
      key ? sealed(*key, zero_nonce, file_key.data(), file_key.size())
          : std::nullopt;
  if (!body)
    return std::nullopt;
  const string header = string(VERSION_LINE) + string(STANZA_PREFIX) +
                        base64_text(share->data(), share->size()) + '\n' +
                        base64_text(body->data(), body->size()) + '\n' +
                        string(MAC_PREFIX);
  const string mac = header_mac(file_key, header);
  return mac.empty() ? std::nullopt : std::optional(header + ' ' + mac + '\n');
}

std::array<uint8_t, NONCE_BYTES> chunk_nonce(uint64_t counter,
                                             bool last) // [Age.md#stream]
{
  std::array<uint8_t, NONCE_BYTES> nonce{};
  for (int i = 0; i < 8; ++i)
    nonce[NONCE_BYTES - 2 - i] = static_cast<uint8_t>(counter >> (8 * i));
  nonce[NONCE_BYTES - 1] = last ? 1 : 0;
  return nonce;
}

std::size_t read_block(std::istream &in, Bytes &block, std::size_t size)
{
  block.resize(size);
  in.read(reinterpret_cast<char *>(block.data()),
          static_cast<std::streamsize>(size));
  block.resize(static_cast<std::size_t>(in.gcount()));
  return block.size();
}

bool at_end(std::istream &in)
{
  return in.peek() == std::istream::traits_type::eof();
}

bool written(std::ostream &out, const Bytes &bytes)
{
  return static_cast<bool>(
      out.write(reinterpret_cast<const char *>(bytes.data()),
                static_cast<std::streamsize>(bytes.size())));
}

bool go_on(const Progress &progress, uint64_t done)
{
  return !progress || progress(done);
}

Result encrypt_payload(std::istream &in, std::ostream &out, const Key &key,
                       const Progress &progress) // [Age.md#stream]
{
  Bytes block;
  uint64_t done = 0;
  for (uint64_t counter = 0;; ++counter) {
    read_block(in, block, CHUNK_BYTES);
    if (in.bad())
      return Result::ReadFailed;
    const bool last = at_end(in);
    const std::optional<Bytes> box = sealed(
        key, chunk_nonce(counter, last).data(), block.data(), block.size());
    if (!box)
      return Result::CryptoFailed;
    if (!written(out, *box))
      return Result::WriteFailed;
    if (!go_on(progress, done += block.size()))
      return Result::Stopped;
    if (last)
      return Result::OK;
  }
}

Result decrypt_payload(std::istream &in, std::ostream &out, const Key &key,
                       const Progress &progress) // [Age.md#stream]
{
  Bytes block;
  uint64_t done = 0;
  for (uint64_t counter = 0;; ++counter) {
    read_block(in, block, CHUNK_BYTES + TAG_BYTES);
    if (in.bad())
      return Result::ReadFailed;
    const bool last = at_end(in);
    const std::optional<Bytes> plain = opened(
        key, chunk_nonce(counter, last).data(), block.data(), block.size());
    if (!plain || (plain->empty() && counter > 0)) // [Age.md#empty-last-chunk]
      return Result::Damaged;
    if (!written(out, *plain))
      return Result::WriteFailed;
    if (!go_on(progress, done += plain->size()))
      return Result::Stopped;
    if (last)
      return Result::OK;
  }
}

struct Header {
  string authenticated; // up to and including "---"
  string mac;
  std::vector<std::pair<string, string>>
      x25519; // share and body of each stanza for this kind of key
};

bool read_line(std::istream &in, string &line, std::size_t &budget)
{
  line.clear();
  for (char c = 0; budget > 0 && in.get(c); --budget) {
    if (c == '\n')
      return true;
    line += c;
  }
  return false;
}

std::optional<Header> read_header(std::istream &in) // [Age.md#header]
{
  Header header;
  std::size_t budget = MAX_HEADER_BYTES;
  string line;
  if (!read_line(in, line, budget) || line + '\n' != VERSION_LINE)
    return std::nullopt;
  header.authenticated = VERSION_LINE;
  string share;
  while (read_line(in, line, budget)) {
    if (line.starts_with(MAC_PREFIX)) {
      header.authenticated += MAC_PREFIX;
      header.mac = line.size() > MAC_PREFIX.size()
                       ? line.substr(MAC_PREFIX.size() + 1)
                       : string();
      return header;
    }
    header.authenticated += line + '\n';
    if (line.starts_with("-> "))
      share = line.starts_with(STANZA_PREFIX)
                  ? line.substr(STANZA_PREFIX.size())
                  : string();
    else if (!share.empty())
      header.x25519.emplace_back(std::exchange(share, {}), line);
  }
  return std::nullopt;
}

std::optional<Bytes> file_key_of(const std::pair<string, string> &stanza,
                                 const Key &secret, const Key &recipient)
{
  const std::optional<Bytes> share_bytes =
      base64_bytes(stanza.first, std::tuple_size<Key>::value);
  const std::optional<Bytes> body =
      base64_bytes(stanza.second, FILE_KEY_BYTES + TAG_BYTES);
  if (!share_bytes || !body)
    return std::nullopt;
  Key share{};
  std::ranges::copy(*share_bytes, share.begin());
  const std::optional<Key> shared = shared_secret(secret, share);
  const std::optional<Key> key =
      shared ? wrap_key(*shared, share, recipient) : std::nullopt;
  const uint8_t zero_nonce[NONCE_BYTES] = {};
  return key ? opened(*key, zero_nonce, body->data(), body->size())
             : std::nullopt;
}

std::optional<Bytes> file_key_of(const Header &header, const Key &secret)
{
  const std::optional<Key> recipient = public_key(secret);
  for (const auto &stanza : header.x25519)
    if (const std::optional<Bytes> key =
            recipient ? file_key_of(stanza, secret, *recipient) : std::nullopt)
      return key;
  return std::nullopt;
}

bool same_text(const string &a, const string &b) // [Age.md#header-mac]
{
  unsigned char difference = a.size() == b.size() ? 0 : 1;
  for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i)
    difference |= static_cast<unsigned char>(a[i] ^ b[i]);
  return difference == 0;
}
} // namespace

std::optional<string> generate_identity() // [Age.md#identity]
{
  Key secret{};
  if (!random_bytes(secret.data(), secret.size()))
    return std::nullopt;
  return upper(bech32(IDENTITY_HRP, secret));
}

std::optional<string> recipient_of(const string &identity)
{
  const std::optional<Key> secret = bech32_key(identity, IDENTITY_HRP);
  const std::optional<Key> shown = secret ? public_key(*secret) : std::nullopt;
  return shown ? std::optional(bech32(RECIPIENT_HRP, *shown)) : std::nullopt;
}

bool valid_recipient(const string &recipient)
{
  return bech32_key(recipient, RECIPIENT_HRP).has_value();
}

uint64_t encrypted_size(uint64_t plain_bytes) // [Age.md#encrypted_size]
{
  const uint64_t chunks =
      std::max<uint64_t>(1, (plain_bytes + CHUNK_BYTES - 1) / CHUNK_BYTES);
  return HEADER_BYTES + PAYLOAD_NONCE_BYTES + plain_bytes + chunks * TAG_BYTES;
}

bool encrypted(std::istream &in) // [Age.md#encrypted]
{
  string start(VERSION_LINE.size(), '\0');
  in.read(start.data(), static_cast<std::streamsize>(start.size()));
  return in.gcount() == static_cast<std::streamsize>(start.size()) &&
         start == VERSION_LINE;
}

Result encrypt(std::istream &in, std::ostream &out, const string &recipient,
               const Progress &progress) // [Age.md#encrypt]
{
  const std::optional<Key> to = bech32_key(recipient, RECIPIENT_HRP);
  Bytes file_key(FILE_KEY_BYTES);
  Bytes nonce(PAYLOAD_NONCE_BYTES);
  if (!to || !random_bytes(file_key.data(), file_key.size()) ||
      !random_bytes(nonce.data(), nonce.size()))
    return Result::CryptoFailed;
  const std::optional<string> header = header_for(file_key, *to);
  const std::optional<Key> payload_key =
      hkdf(file_key.data(), file_key.size(), nonce, "payload");
  if (!header || !payload_key)
    return Result::CryptoFailed;
  if (!(out << *header) || !written(out, nonce))
    return Result::WriteFailed;
  return encrypt_payload(in, out, *payload_key, progress);
}

Result decrypt(std::istream &in, std::ostream &out, const string &identity,
               const Progress &progress) // [Age.md#decrypt]
{
  const std::optional<Key> secret = bech32_key(identity, IDENTITY_HRP);
  const std::optional<Header> header = read_header(in);
  if (!header)
    return in.bad() ? Result::ReadFailed : Result::NotEncrypted;
  const std::optional<Bytes> file_key =
      secret ? file_key_of(*header, *secret) : std::nullopt;
  if (!file_key)
    return Result::WrongKey;
  if (!same_text(header_mac(*file_key, header->authenticated), header->mac))
    return Result::Damaged;
  Bytes nonce;
  if (read_block(in, nonce, PAYLOAD_NONCE_BYTES) != PAYLOAD_NONCE_BYTES)
    return in.bad() ? Result::ReadFailed : Result::Damaged;
  const std::optional<Key> payload_key =
      hkdf(file_key->data(), file_key->size(), nonce, "payload");
  return payload_key ? decrypt_payload(in, out, *payload_key, progress)
                     : Result::CryptoFailed;
}

} // namespace age

} // namespace AFS_Core

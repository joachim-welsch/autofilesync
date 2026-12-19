# Age

Module comment for the module `afs_core.age` (Age.cppm / Age.cpp).

## age

Encrypts and decrypts streams in the age file format, version 1, with one X25519 recipient
(specification: age-encryption.org/v1, C2SP "age"). The open format is the point: a file this
module wrote can be opened with the age command line tool and the key alone, so nobody depends
on this program to get their data back. Only what the targets need is implemented - X25519
recipients, binary output; no passphrase recipients, no armor, no plugins. OpenSSL supplies the
primitives (X25519, HKDF-SHA-256, HMAC-SHA-256, ChaCha20-Poly1305).

## Result

Decryption tells apart a file that is no age file (NotEncrypted), one that none of the given
keys opens (WrongKey) and one that is an age file for this key but altered or cut short
(Damaged): the callers act differently on each - copy as it is, ask for the key, report damage.

## Progress

Called after every chunk with the plain bytes handled so far; returning false stops, which the
copy uses for its stop request and its progress display.

## identity

The secret key as the age tool writes it, "AGE-SECRET-KEY-1..." (Bech32, upper case), and the
public key that belongs to it, "age1...". Encrypting needs only the recipient, so a machine
that backs up does not have to hold the secret.

## bech32

Bech32 as in BIP 173 without its length limit, which age does not apply. A text in mixed case
is refused, as the format demands; the checksum catches a mistyped character.

## base64

Standard alphabet without padding, as the header uses it. Decoding insists on the canonical
form: text that decodes but would encode differently is refused, like the age tool does.

## header

The version line, one stanza per recipient ("-> X25519 <ephemeral share>" and the wrapped file
key on the next line) and the "---" line with the header MAC. Stanzas of other kinds are read
over and still covered by the MAC, so a file encrypted for several recipients opens with ours.

## header-bound

A header of one recipient has 168 bytes. Reading stops after 64 KiB, so a large file that
merely starts like an age file is not read to its end in search of the "---" line.

## shared_secret

An all-zero result of X25519 is refused: it comes from a low-order point, and the format
requires rejecting it.

## empty-salt

HKDF with no salt: OpenSSL refuses a null salt pointer, and leaving the salt unset gives the
same result the standard defines for an empty one.

## header-mac

HMAC-SHA-256 over the header up to and including "---", keyed from the file key. Compared
without an early exit.

## stream

The payload is cut into chunks of 64 KiB, each sealed with ChaCha20-Poly1305 under a nonce of
an 11-byte big-endian chunk counter and one byte that is 1 for the last chunk. The last-chunk
flag is what makes a file cut at a chunk border fail instead of passing for a shorter one.

## empty-last-chunk

Only an empty file has an empty chunk. A file whose length is a multiple of the chunk size
ends with a full last chunk; an empty one after it would be a second way to write the same
content and is refused.

## encrypted_size

The size of the encrypted file follows from the plain size alone: 168 bytes of header, 16 of
nonce and 16 per chunk. The comparison of an encrypted target relies on it
(FileDifference.md#encrypted-target).

## encrypted

Whether a stream starts with the version line. Reads those bytes and leaves the stream there.

## encrypt

A new file key and a new ephemeral key for every file, so the same content never gives the
same file twice.

## decrypt

Writes plain chunks as they are authenticated. That a file was cut short only shows at its
end, so the caller must discard the output unless the result is OK
(TargetEncryption.md#decrypt_file).

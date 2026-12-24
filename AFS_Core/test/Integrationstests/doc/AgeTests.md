# AgeTests

Module comment for AgeTests.cpp.

## patterned

Bytes that differ from chunk to chunk and include every value, so a chunk that was swapped,
repeated or shifted does not go unnoticed.

## key-form

The prefixes and lengths the age tool gives its keys, and that an identity always has the
same recipient.

## mistyped

One wrong character, a shortened key, a recipient in place of an identity and mixed case are
all refused (Age.md#bech32).

## sizes

Empty, one byte, and one below, at and above a chunk border and several chunks: each comes back
unchanged and has the size Age.md#encrypted_size foretells.

## broken-streams

BreakingSource hands out what it was given and then throws, the way a file on a drive that
went away does; FullSink takes a number of bytes and then no more, like a full drive. Both
must come out as ReadFailed and WriteFailed at every place a stream is touched - header,
payload nonce and chunk - and never as Damaged or NotEncrypted, which would tell the user
that a sound backup is broken. A header of one recipient has 168 bytes, the payload nonce 16.

## stanza

The share and the body of a stanza must be base64 without padding and without loose bits in
the last character (Age.md#base64), and have the size of a key and of a wrapped file key.
A stanza that is not is one this identity cannot open - the result is WrongKey before any
byte is written. The positions follow from the fixed header: version line 22, stanza prefix
10, share 43 characters.

## damaged

A flipped bit in the payload, in the header MAC and in the payload nonce, a missing last byte,
a cut exactly after the first chunk, after the nonce and inside it, and an appended byte: all
are damage, none passes for a shorter or longer file (Age.md#stream).

## age-tool

The real check of the format: the age tool opens a file of ours and we open one of its, and
its file has the size we foretell. Skipped where the tool is not installed, so it is no
obstacle to a build machine - and no proof there either.

## samples

For a cross-check against another implementation without the age tool: with AFS_AGE_SAMPLES
naming a directory, the test writes a key and encrypted samples there and opens every
"theirs_*.age" it finds against its ".plain". `tools/ageCrossCheck.py` is the other side - an
independent implementation on python-cryptography that opens ours and writes theirs. Run the
test, the script, and the test again.

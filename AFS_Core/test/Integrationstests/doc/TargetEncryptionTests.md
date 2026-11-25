# TargetEncryptionTests

Module comment for TargetEncryptionTests.cpp.

## TargetEncryptionTest

Encrypted targets through the sync classes and Synchronize: the key (EncryptionKey.md), the
copy (SyncFile.md#encrypted-copy), the comparison (FileDifference.md#encrypted-target) and
restoring (Restore.md#decrypted). Each test starts with a fresh key; the key file of the test
build lies in the temp directory and is removed with the test.

### bin-of-its-own

restore::find lists the recycle bin whatever the item, so the tests that count what can be
restored need a bin that holds nothing but their own files.

## opened

Decrypts with the age module itself rather than through TargetEncryption, so the tests of the
latter do not check it against itself.

## key

The file is what `age -d -i` reads, private to the owner, and a second create() is refused.

## adopt

Blanks around the key and lower case are accepted; a cut key and a recipient are not, and a
refused key leaves the present one in place.

## earlier-keys

A file written under the first key still opens after a second key was adopted, and adopting
the same key twice adds nothing (EncryptionKey.md#identities).

## pass

The target holds age files of the foretold size with the source's time, an empty file
included, and a second pass finds nothing to do.

## criteria

Time, size, content and all three: an up-to-date encrypted target is equal under each.

## plain-leftover

A plain copy in the target with the same content, size and time is still replaced
(FileDifference.md#encrypted-target).

## switched-off

With the option off again, an encrypted copy in the target is replaced by the plain file under
every criterion; a larger target file that only happens to have that size is not
(FileDifference.md#left-encrypted).

## version

An earlier version kept by the father-son principle is encrypted like the file and comes back
readable through restore, staying in the target.

## bin

A file the pass deleted from the target comes back from the recycle bin readable and leaves
the bin.

## foreign-age-file

An age file encrypted for somebody else is not ours to open and is restored byte for byte.

## recipient-only

A machine with the public key alone still encrypts; it can neither verify by content nor
decrypt until the secret key is put in.

## refusal

Two-way, move tracking and a missing key each give their own reason; an item without the
option is never refused.

## pass-refused

Through Synchronize, an item without a key copies nothing - in particular not a plain file -
and the pass carries the reason as its error (Synchronize.md#encryption-refused).

# TargetEncryption

Module comment for the module `afs_core.target_encryption` (TargetEncryption.cppm / TargetEncryption.cpp).

## target_encryption

What a synchronisation with an encrypted target (SyncItem.md#encrypt_target_) needs on top of
the format (Age.md) and the key (EncryptionKey.md): files instead of streams, and the rules
for what can be encrypted at all. Only contents are encrypted; names, sizes and times stay
visible in the target, which is what lets comparison, deletion, earlier versions and restoring
work as they do for a plain target.

## refusal

Why an item cannot run encrypted, as a text for the user, or nothing. Two-way synchronisation
and move tracking compare and carry contents in both directions and are not built for a target
they cannot read; a remote source would have to be fetched before it could be encrypted; and
without a recipient there is nothing to encrypt for. The dialog prevents these combinations
(SyncItemDialog.md#encrypt-target); this is the guard for a configuration edited by hand or
copied without its key. Refusing the whole item is deliberate: the alternative would be to
write plain files into a target the user believes to be encrypted.

## encrypt_file

Encrypts for the configured recipient. Needs no secret key.

## decrypt_file

Tries every secret key this machine has (EncryptionKey.md#identities). Whatever was written
before a failure is removed again, so no caller is handed half a file; a file that could not
even be opened for writing is left alone, since it was not ours.

## holds

Whether an encrypted file is the encryption of a given plain file: decrypts into a buffer that
compares against the plain file as it goes, so nothing is written and nothing is held in
memory. No answer without a key that opens the file.

## scratch_file

A name in the temp directory for the encrypted copy that precedes an upload
(SyncFile.md#encrypted-copy), unique per process and call.

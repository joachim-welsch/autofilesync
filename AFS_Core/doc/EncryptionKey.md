# EncryptionKey

Module comment for the module `afs_core.encryption_key` (EncryptionKey.cppm / EncryptionKey.cpp).

## encryption_key

The key of the encrypted targets (TargetEncryption.md): one for the whole configuration, so
the user has one thing to keep safe, not one per synchronisation.

## identity_file

"age-identity.txt" next to the configuration, readable by the owner only
(FilesystemUtil.md#private-files). It has the form the age tool's key generator writes - comment
lines and the secret key on a line of its own - so `age -d -i` takes the file as it is. It is
deliberately not sealed for the Windows account like the password key (SecretBlob.md): the
whole point of the open format is that the key works outside this program, and the user is
told to keep a copy elsewhere. The test build keeps the file in the temp directory, for the
reason given under ItemStatus.md#directory.

## identities

Every secret key in the file, the current one first. A key that is put in later
(#adopt) is added in front and the earlier ones stay: files written under them are still in
the targets, and dropping their key would lock the user out of them.

## identity

The current secret key, if this machine has one. Needed only to decrypt.

## recipient

The public key, kept in the configuration (Settings.md#encryption_recipient_), because
encrypting must work wherever the configuration goes - also in the background service and on
a machine that was given the configuration but not the secret.

## create

Makes the key once. Refused when a key or a recipient exists: a second key would silently
start encrypting under something the user has never seen or saved.

## adopt

Takes a secret key the user typed or pasted - surrounding blanks and lower case are accepted -
and makes it the current one. For moving to a new computer and for restoring there.

# SshAccount

Module comment for the module `afs_core.ssh_account` (SshAccount.cppm / SshAccount.cpp).

## host_key_

The server's expected host key as an OpenSSH public key line. The account dialog fills it
with the key the user confirmed by fingerprint (SshAccountDialog.md#host-key-confirmation); a
phone's account carries the key the phone sent when it paired (Device.md#Device), because a
phone changes its address and known_hosts files keys under addresses
(SshHostKeyVerification.md#verify_pinned_host_key). Empty only for accounts from older
configurations or saved while the server was unreachable: those are checked against
known_hosts as before.

## key_file_

The file with the private key the account logs in with, as a UTF-8 path; empty for an
account that logs in with its password. With a key file `password_` is the passphrase of
the key - empty when it has none - and is stored encrypted like every password
(SshLogin.md#ssh_login). Only the path is kept, not the key: the file stays where the user's
other SSH programs expect it, and a key that is replaced there is the one used next time.

## port_

22 unless the configuration says otherwise (Config.md#ssh-port); a phone's SFTP server cannot
bind a port below 1024 and announces its own with every hello.

## sealed_password_

The stored ciphertext of a password that could not be decrypted when the configuration was read
(PasswordCrypto.md#unusable-key). The account has no password then, and the next save would
replace the ciphertext with an encrypted empty string - losing a password whose key may only
have been out of reach for a moment. Config writes this value back instead, until a new
password is set.

## url_

The address of a WebDAV server, for instance `https://cloud.example.org/remote.php/dav/files/anna`.
An account with an address is a WebDAV account and `host_`, `port_` and `host_key_` are unused;
an account without one is an SSH account. Both kinds live in one class and one list because
everything else treats them alike: a synchronisation names its remote side as `<account>:/path`,
and the remote functions pick the protocol from the account (SyncFileSsh.md#webdav-dispatch).
The class keeps its name from the time when SSH was the only kind.

## google_drive_

Marks a Google Drive account. Its `url_` is the address of Google's API (another one only in
the tests), `password_` holds the refresh token the login produced, and it is stored encrypted
like every password. `user_`, `host_` and `port_` are unused. webdav() is false for such an
account although it has an address.

## one_drive_

Marks a OneDrive account. Like a Google Drive account (#google_drive_) it carries the address
of the provider's API in `url_` and the refresh token in `password_`.

## cloud_drive_

Which cloud drive the account belongs to, if any. One value instead of a flag per provider,
because an account is at most one of them; the questions google_drive(), one_drive() and
dropbox() read it.

## dropbox

Marks a Dropbox account. Like the other cloud drives (#google_drive_) it carries the address of
the provider's API in `url_` and the refresh token in `password_`.

## s3

Marks an account at an S3 service. `url_` holds the endpoint, `user_` the access key,
`password_` the secret key and `region_` the region the requests are signed for (S3.md#signature).

## computer

Marks the account of a paired computer (Config.md#computer-accounts). It has neither host nor
user nor password: the name is the device id, and everything else is in the device entry.

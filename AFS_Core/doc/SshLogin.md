# SshLogin

Module comment for the module `afs_core.ssh_login` (SshLogin.cppm / SshLogin.cpp).

## ssh_login

The one place where an SSH account logs in, for the libssh sessions of Linux and macOS and
the libssh2 sessions of Windows alike. An account with a key file (SshAccount.md#key_file_)
logs in with that key and nothing else; an account without one sends its password. There is
no falling back from the key to the password: with a key file the password field holds the
passphrase of the key, and that must never be sent to a server as a login.

## key_file_refusal

Why the key file of an account cannot be used, as the id of a message for the user, or
nothing when it can or the account has none. Asked by the account dialog before it saves, so
that a wrong file is found there and not as "authentication failed" in the log of the first
pass. The file is judged by how it begins: nothing readable is a missing file, a line that
starts with a key type is the public half - the mistake made most often, the two files lie
side by side -, PuTTY's own format is named because the way out is a conversion, and
anything else that is not a PEM or OpenSSH private key is unknown. With libssh the key is
then opened with the passphrase; libssh2 has no call for that, so on Windows a wrong
passphrase shows only at the login.

## content_of

The whole key file. The name is UTF-8 and is turned into a path first, so a user name with
an umlaut in the path works on Windows too.

## passphrase

The password of the account is the passphrase, and it is always handed over, empty or not:
without one libssh would ask on the terminal for the passphrase of an encrypted PEM key, and
a background service has no terminal. A key without a passphrase ignores it.

## accepted

Logs the session in and says whether the server took it. With a key file the server is
offered that key; a file that cannot be opened is a refused login like a key the server does
not know.

## accepted-windows

The same for libssh2. The key is handed over as text instead of a file name: libssh2 opens a
name with the narrow C runtime, which cannot represent every path (content_of). The public
half is left out; the OpenSSL build of libssh2 derives it from the private key.

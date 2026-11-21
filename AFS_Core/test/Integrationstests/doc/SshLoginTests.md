# SshLoginTests

Module comment for SshLoginTests.cpp. Unix only: the keys are made and the server is prepared
with libssh.

## generate_key

A fresh Ed25519 key pair per test: the private half goes into a file, with or without a
passphrase, and the public half comes back as the line an authorized_keys file takes. No key
lies in the repository.

## AuthorizedKeys

Lets the SSH test user be logged in with the given keys for as long as the object lives. It
logs in with the test password, appends the lines to `~/.ssh/authorized_keys` through SFTP
and puts everything back afterwards: the file's old content, or no file, and no `.ssh`
directory if there was none. The server needs nothing set up for it beyond what the other
SSH tests need, as long as it accepts keys at all, which is OpenSSH's default.

## SshKeyFileTest

Two key files in a directory of the test's own, one of them with a passphrase. Needs no
server.

## SshLoginTest

The key files plus a directory with one file that is read through the server. The account
is added to the configuration by the test and removed afterwards.

## AKeyFileThatCannotBeUsedSaysWhatIsWrongWithIt

SshLogin.md#key_file_refusal, case by case: a missing file, the public half, a PuTTY key,
a file that is no key, and a key that does not open - without, with a wrong and with the
right passphrase.

## AnAccountWithAKeyFileLogsInWithoutAPassword

The account carries a key file and no password, the server knows the key: a directory is
listed and nothing is reported.

## AKeyWithAPassphraseLogsInWithThePasswordOfTheAccount

The same with an encrypted key; the passphrase stands where the password would
(SshAccount.md#key_file_).

## ASynchronisationRunsThroughAnAccountWithAKeyFile

A whole pass of a directory item whose source lies on the server: the login is the same one
for every remote call, so one copy shows that the item works.

## AKeyTheServerDoesNotKnowIsARefusedLoginAndThePasswordIsNotSentInstead

The key is not installed, and the account's password field holds the real password of the
test user. The login must fail all the same: with a key file that field is a passphrase, and
sending it would hand a passphrase to whatever server answers (SshLogin.md#ssh_login). It is
one refused login and ends the item, like a wrong password
(SyncSshFailureTests.md#ARefusedLoginIsNamedOnceAndEndsTheItem).

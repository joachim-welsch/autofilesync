# SshAccountsTest

Module comment for SshAccountsTest.cpp.

## add_account

The direct route Datei → Neu → SSH-Verbindung; AddSshAccountTest covers the other route
through the "SSH-Verbindungen" list dialog. No server is contacted when an account is created,
so these tests run without one.

## delete-warning

The confirmation warns when a synchronisation refers to the account by its name prefix; both
cases are tested, with and without such a synchronisation, so the warning is neither missing
nor always there.

## rename

The in-place rename in the list has to carry the name into every synchronisation that uses it
(Config::update_ssh_account_references); the target path of the item is what the user would
otherwise have to fix by hand.

## key-file

An account with a key file instead of a password is saved with the path of the file
(SshAccountDialog.md#key-file), and the public half of a key - the file next to it, picked by
mistake - is refused with a message that says so. The private key is a fresh one made by
libssh, because the dialog opens the file to check it; on Windows, where only the form of the
file is checked, a file of that form is enough. Both files lie in the sandbox and are removed
by the test.

## rejected-input

Validate() rejects a short name, a colon, a name with characters outside letters, digits,
underscore and dash, and a duplicate, each with a "Validierungsfehler" box that leaves the
dialog open; the driver cancels it (SshAccountDialogDriver.md#rejected-input-keeps-the-dialog-open).
The colon gets its own message because it is the separator of "name:/path"
(SshAccountDialog.md#colon-first); the space stands for every other rejected character.

## port

A port typed into the dialog reaches the account (SshAccountDialog.md#port); the default of 22
is covered by every other test, which leaves the field alone.

## host-key-answer-counts

add_account() answers the dialog's host key question (SshAccountDialogDriver.md#host-key-question),
and the watcher records that answer like any other. A test that then counts the answered
messages sees that one first; the message under test is the last one.

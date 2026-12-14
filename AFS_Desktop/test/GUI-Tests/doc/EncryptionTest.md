# EncryptionTest

Module comment for EncryptionTest.cpp.

## RestoredKey

The key file lies in the sandbox configuration directory and the recipient in the settings;
both are put back to "no key" before and after each test, so a test neither finds nor leaves
a key.

## keep_key_and_confirm

What a user does in the key dialog the first time: read the key, tick that it is stored, OK.
Checks on the way that OK was locked before the tick (EncryptionKeyDialog.md#kept).

## first-key

Ticking "Ziel verschlüsseln" without a key opens the key dialog; confirmed, the tick stays and
a key exists whose recipient is the configured one.

## cancelled-key

Cancelling the key dialog takes the tick back. The helper that sets the box reports failure
then, which is the expected outcome here and therefore not asserted.

## locks

With a key present no dialog appears; the option shows its hint, clears and locks two-way,
move tracking and content comparison and sets time and size, and a line under the kinds of
synchronisation says why two-way is locked. Unticked, the locks open again
(SyncItemDialog.md#encrypt-target). Two-way in turn locks the option and says so beside it
(SyncItemDialog.md#mode-locks).

## end-to-end

"Einmal" on an encrypted item leaves an age file in the target that decrypts to the source.

## menu

The menu entry shows the present key and changes nothing.

## restore-tree

After "Einmal" on an encrypted tree item the menu entry opens the dialog with that item's
target already chosen; with a destination given, "Zurückholen" reports two restored files and
both lie readable in the destination. The dialog is usable again afterwards.

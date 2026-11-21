# EncryptionKeyDialog

Module comment for EncryptionKeyDialog.h / EncryptionKeyDialog.cpp.

## EncryptionKeyDialog

Shows the key of the encrypted targets (EncryptionKey.md) and lets the user copy it, save it
to a file or put in the key of another computer. Opening it without any key makes one: the
dialog is reached either from the menu or by ticking "Ziel verschlüsseln" for the first time
(SyncItemDialog.md#encrypt-target), and in both cases a key is what the user came for.

## show_key

The key field is read-only and wide enough for the 74 characters of a key, so it can be read
and compared without scrolling. With only the public key present - a configuration copied
from another computer - the field is empty and a line says what that means.

## kept

OK stays locked until the user confirms having stored the key. Losing it loses every encrypted
file, and that is the one thing this dialog must not let anyone click past. Without a secret
key on this machine there is nothing to confirm and OK is free.

## on_adopt

The entered key becomes the current one and earlier keys stay readable
(EncryptionKey.md#identities), so no confirmation is asked for; a text that is no key is
refused with a message.

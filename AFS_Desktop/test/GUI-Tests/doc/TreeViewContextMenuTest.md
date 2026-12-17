# TreeViewContextMenuTest

Module comment for TreeViewContextMenuTest.cpp.

## edit_and_delete_enabled_for

Mirrors Canvas::show_context_menu's own item set and how wxWindow::PopupMenu() primes it
(SetInvokingWindow(), then UpdateUI()) - the actual native popup cannot be driven headlessly
(see UserActions.cpp's activate_menu_item()), so this exercises the same wxUpdateUIEvent path
without opening one.

## SourceTree

Switches to the tree view and looks up the source tree and the node of the sandbox
synchronisation; the view is created anew by the switch, so both are only taken afterwards.

## keys-and-double-click

Double click and Return open the dialog, Delete asks and deletes - each with the real mouse or
key, since each reaches Canvas through an event of the control. The proof for the dialog is the
one of the list (SyncItemManagementTest.md#edit-routes): the source typed into it is in the
configuration afterwards. Delete is pressed on a plain folder first, where nothing may happen.

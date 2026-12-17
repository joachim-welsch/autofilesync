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

## ContextMenu

The menu as Canvas builds it for the current selection (Canvas.md#fill_context_menu), without
the native popup, which cannot be driven.

## choose

Stands for picking an entry: the popup sends the same menu event to the Canvas it was opened on.

## menu-by-node

The three kinds of node offer different entries, and none offers one that could not act on it.

## toggle

"Active" switches the synchronisation off and on again in the configuration. The tree is built
anew by that, so the selection is checked too: the second pick must still find the item.

## new-here

Picked on the target side, so that the side matters: the folder must arrive as the target and
the source stay empty. The dialog is read and cancelled; nothing is added.

## open-folder

Only the failure is tested: a folder that exists would start the desktop's file manager, which
the test could neither see nor close.

## ShownDialog

What the dialog for a new synchronisation showed when it opened; the placeholders tell a
dialog that never came from one with empty fields.

## drop

A real drag from the file manager cannot be simulated, so the test enters where the drop target
hands over: Canvas::on_dropped(). The three drops cover the rules - a folder becomes the side
it was dropped on, a file as source makes a file synchronisation, a file on the target stands
for its folder. Each dialog is read and cancelled, so nothing is added.

## add_neighbour

A second synchronisation beside the sandbox one, put straight into the configuration. Only
then does the sandbox folder have a node of its own on both sides: a folder that leads to a
single synchronisation is written into that one's label (TreeCtrl.md#chains).

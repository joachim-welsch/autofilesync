# ViewCommands

Module comment for the module `afs_desktop.view_commands` (ViewCommands.cppm / ViewCommands.cpp).

## view_commands

What the list, the table and the tree have in common when the user acts on a synchronisation
in them: sending a command to the main window, the context menu of one synchronisation, the
folder a side stands for, and taking a drop from the file manager. Kept in one place so that
the three views offer the same and stay alike when one of them changes.

## request

Sends a menu command to the main window, which owns editing, switching and deleting. Queued
rather than processed at once: a dialog would otherwise open in the middle of the control's own
mouse or key handling.

## request_new_sync

Asks the main window for a new synchronisation with the path as source or target
(MainWindow.md#on_new_sync_here). Queued because the program the user dragged from waits until
the drop returns, and a modal dialog inside it would keep that program hanging.

## fill_item_menu

The menu of one synchronisation: edit, active, open source folder, open target folder, delete.
single is false when several are selected (GridCtrl.md#several-rows): editing and opening a
folder need one, switching and deleting act on all. A side on another device cannot be shown by
the file manager and is greyed out (LocalPresence.md#remote).

## folder_of

The folder a side stands for: the path itself, or for a file synchronisation the folder the
file lies in - the file manager shows folders.

## PathDropTarget

Takes files and folders dragged in from the file manager. Only the first one counts: each would
need a dialog of its own, and a row of dialogs after one drop is not what the user asked for.

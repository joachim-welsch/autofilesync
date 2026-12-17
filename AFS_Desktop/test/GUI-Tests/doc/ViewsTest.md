# ViewsTest

Module comment for ViewsTest.cpp.

## AnsichtWechselZeigtGleicheSynchronisationen

Each switch is checked twice: the new view shows both synchronisations, and the previous view
is gone - MainWindow destroys the old window rather than hiding it, and a leftover would keep
answering find_sync_item() for the wrong view.

## edit_and_delete_enabled_for

Same construction as in TreeViewContextMenuTest: the native popup cannot be driven, so the
menu is built like ListWindow/GridWindow::show_context_menu build it and primed the way
PopupMenu() primes it, which runs MainWindow::on_update_sync_item_selected for the invoking window.

## context-menus

The list and the grid have Edit and Delete as the tree has, guarded by the same update rule,
but each view answers "what is selected" differently (ListCtrl::get_selected, the grid cursor).
The grid test moves the cursor through the grid's API: a click on a cell would start the
in-place editor on some platforms, and the cursor is what GridCtrl::get_selected reads.

## status-column

A new item says that it has not run; after "Einmal" the list shows the pass on its own, through
the timer tick of the main window, and the grid shows the same text in a cell that cannot be
edited. The status files are removed with the sync state in TearDown (GuiTest.md#sync-state-removed).

## tree-status

The tree shows the same status text as the list, after the folder and the name of the
synchronisation, and follows a pass through the same timer tick. The folder must stay in front,
since it is what the tree is sorted by in the reader's eye. The hint of a node is asked for with
the event the control sends on hovering; the pointer itself cannot be parked reliably.

## tree-locations

A server and a phone are put straight into the configuration; pairing a phone needs the phone.
The target tree then has three places in a fixed order, the phone under its name instead of its
id, and the remote path below its place in one node. The item that takes the whole phone has
no folder of its own: its node is the phone's.

## tree-chains

One synchronisation: its whole path is one node below this computer. A second one beside it:
the folder they share becomes a node, and each of the two only says its own name below it. The
view is switched away and back in between, since the configuration is changed behind the
window's back and only a new tree reads it.

## tree-missing

The source is deleted while the tree is shown; the mark has to come by itself and go again when
the folder is back. The times cover one round of the background check (LocalPresence.md) and
the timer tick that shows it. The target is deleted too and must stay unmarked: a pass would
simply create it again.

## grid-editing

The grid writes straight into the configuration when a cell edit ends, so the configuration is
the thing to read afterwards. The empty source is the one value the grid rejects, with a
message box and the old value put back - both are checked, because a rejected value that stays
on screen would look accepted.

## empty-hint

Starts from the empty configuration the fixture provides. The button is clicked for real,
because the hint is all a new user has to go on. The hint must give way to the view with the
first synchronisation, in every view, and come back with the last one deleted - here from the
table, so that the rule is seen to hold outside the list too. The hint is waited for: the fixture reads the
configuration of the previous test back in without telling the window, and the hint follows on
the next status tick (MainWindow.md#empty_hint).

## list-entries

What a row of the list says: source and target by their last names with the arrow, the check
box for "active", the sign in front of the status, and the mark of a missing source. The box
is cleared through the control and the "unchecked" event sent, which is what a click on it
amounts to; the configuration is what must change.

## list-order

The order is the configuration's, so that is what is read after "move up"; the list must show
it and keep the moved item selected, so that it can be moved on. The items are added to the
configuration directly, and the view is rebuilt by switching views.

## remembered-view

A test cannot restart the program, so only the writing is checked: each view switch stores the
view under the key the start reads.

## list-clicks

The double click beside the rows is a real one, below the last row: the list reports
activation only for rows, and that is the point. The rename is done in the dialog, which is
how a name changes; afterwards the main window selects the item under its new name. The right
click is sent as the list's own item event, because the popup menu that follows a real one is
native and would block the test; what counts is that the clicked row is selected before the
menu asks what is selected.

## list-keys

The key is sent as the list's own key event, which is what a pressed key arrives as; a
simulated key would go to whatever has the focus. "Open target folder" is tried on a folder
that is not there, so that the message is tested and no file manager is started. The drop test
of the list shares grid-drop. Space and Ctrl+Up are pressed for real, because
the list control has its own idea of both - Space would open the synchronisation, and the
arrows would only move the selection - and only a real key shows which one wins.

## grid-clicks

A single click on the name only selects the row - it used to open the dialog. The right click
is sent as the grid's own event, because the popup menu that follows a real one is native and
would block the test; what counts is that the cursor is on the clicked row before the menu
asks what is selected.

## grid-sorting

The items are put into the configuration in an order no sorting gives, so that each of the
three states of a heading - ascending, descending, as configured - is told apart. The first
two clicks are real ones on the heading, the rest goes through sort_by(), which is all the
click handler calls. The configuration is read at the end: sorting is display only, the order
there is the order of the passes. The status test uses a switched-off item and one that has
never run, the two kinds that need no pass, and checks that urgency and not wording decides.

## grid-keys

The key is handed to the grid's event handler instead of typed: a simulated key goes to
whatever has the focus, and under a window manager that is not reliably the grid. The handler
is the one a real key reaches. Enter must open the dialog for the row the cursor is in, Delete
must ask before it deletes.

## grid-menu

The menu is built without being shown - a native popup would block the test. On a row it has
the tree's commands with both folders; beside the rows only "new synchronisation". "Active" is
sent the way the menu sends it, to the main window; "open source folder" is tried on a folder
that is not there, so that the message is tested and no file manager is started.

## grid-missing

As tree-missing, for the table: the mark comes and goes by itself. Read through shown(), which
is what the renderer draws; the cell's value must stay the bare path, because the cell can be
edited and its value is what gets saved.

## grid-drop

For the table and the list alike: a drag from a file manager cannot be simulated; the test starts where the drop target hands
over, at on_dropped(), and reads what the dialog was opened with.

## grid-filter

The text is set in the field, which sends the same event as typing. Checked are the three
things a user would look for - a folder in other case than typed, a name, a type - then a text
nothing contains, and the emptied field, which must bring all rows back.

## grid-remembered

Changing the view destroys the table and builds a new one, which reads the settings as a
start of the program does. Dragging a column border cannot be simulated reliably, so the width
is set and the grid's "column sized" event sent, which is what the drag ends with. The other
window width shows both halves of the rule: the chosen width stays, the untouched columns
still follow the window.

## grid-several

Three rows, the outer two selected through the grid's API - a Ctrl click cannot be simulated
reliably. "Active" and "delete" are sent the way menu and toolbar send them. The row in
between is the control: it must stay switched on and must be the one left. The right click on
a selected row is checked because it used to reduce the selection to that row. The context menu
is updated the way a popup is, through the window chain up to the main window, because that
is where the edit command's state is decided; the menu bar and toolbar ask the main window
directly.

## grid-device-path

A side on a phone is shown with the phone's name; typed back from the cell it would lose the
device's id. The cell must refuse editing, while the ordinary folder next to it stays editable.

## BaumZeigtDateiUndOrdnerSymbole

A synchronisation of type Datei ends in a file leaf, the other types in a folder; the image
index is what the tree shows. The folder is compared against the file index only: which of the
folder images a node carries depends on whether it is expanded.

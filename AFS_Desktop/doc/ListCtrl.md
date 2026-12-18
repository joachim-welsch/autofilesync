# ListCtrl

Module comment for ListCtrl.h / ListCtrl.cpp.

## selection-restored

Rebuilding items from scratch drops any selection; restore it by name (select()) so editing an item doesn't
force the user to re-click it before they can edit/delete it again.

## order

The list shows the synchronisations in the order a pass works them off, and is the place to
change it: "move up" and "move down" in the context menu, or Ctrl+Up and Ctrl+Down. The order
is part of the configuration (Config.md#move_by_name) and saved at once. Ctrl is read from the
key event itself, which the list control hands to the list before its own arrow handling: the
list event carries no modifiers, and asking the keyboard state separately missed the key. The table and the
tree can sort or group and so are no place for it.

## sides

The third column says what a synchronisation does: source and target with an arrow between
them. A local side is given by its last folder or file name - enough to recognise it, short
enough for the list to stay narrow; the table shows the full paths. A side on another device
is shown whole, with the device's name (PhoneDirDialog.md#display_path), because its last name
alone would not say where it is. A local side that is missing is marked as in the tree and the
table (LocalPresence.md), updated with the status on the timer tick.

## checkbox

The check box in front of the name switches the synchronisation on and off, as the column
"Active" does in the table. While the rows are being filled the boxes are set from the
configuration, which must not be taken for the user's clicks - some platforms report a box set
by the program as checked or unchecked, too. A click is written to the configuration at once;
the status column then says "switched off" or what it said before. Space switches the box of
the focused row, as with any check box; the list control would otherwise take Space for
opening the synchronisation, which Enter and the double click already do. Space is therefore
taken from the plain key event, before the control sees it: wxMSW turns Space into an
activation and never reports it as a list key, so a list key handler would not get it there.

## activated

A double click on a row and Enter both open the dialog, through the main window's edit
command as in the tree and the table, so that a renamed item is selected again afterwards
(MainWindow::on_edit_sync). The control reports only real rows: a double click beside them
opens nothing, where the former handler of the raw double click took whatever row was
selected.

## right-click

The context menu acts on the selected row, so a right click on a row selects it first. A
right click beside the rows leaves no item event, only the menu event; right_clicked_ tells the
two apart, because the menu event itself does not say where it was asked for in a way that is
the same on every platform. Beside the rows the selection is removed, so that the menu cannot
act on a row the user did not point at.

## context-menu

On a row the menu of the synchronisation (ViewCommands.md#fill_item_menu), the same as in the
table. Beside the rows, and with nothing selected, only "new synchronisation". Asked for by
keyboard, the menu belongs to the selected row. The menu is popped up by the list itself, so
that it gets the two "open folder" commands; the others go on to the main window.

## keys

Enter opens the dialog (activated), Delete deletes after the question, as in the tree and the
table. Space switches the check box (checkbox), Ctrl+Up and Ctrl+Down move the row (order).

## drop

A folder or file dragged from the file manager onto the list starts a new synchronisation with
it as the source (ViewCommands.md#request_new_sync), as in the table: the list has no side to
drop on, and what a user drags in is what they want synchronised.

## items-only

Only the items are cleared: ClearAll() also deletes the columns, and the name and status
columns are created once in the constructor.

## refresh_status

Fills the status column (ItemStatusView.md#item_status_view), with the sign of the status in
front (ItemStatusView.md#symbol), and the sides column without rebuilding the rows, so
the selection and the scroll position stay. Called on every timer tick of the main window
(MainWindow.md#refresh_item_status); a row whose text is unchanged is not touched, which keeps
the list from flickering.

## fit_columns

The name column fits the longest name, the status column its longest text, each with a lower
bound. Refitted whenever a status text changed, because an error line is much longer than
"synchronised". The widths are measured from the texts here: the control's own automatic width
is worked out only when it paints and came out too narrow for a longer name, so that the name
ran into the status.

## header-repaint

After the widths were set, the header kept showing the old ones until something else made it
repaint, so the titles stood beside their columns. The control's parts are refreshed explicitly.

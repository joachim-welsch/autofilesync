# GridCtrl

Module comment for GridCtrl.h / GridCtrl.cpp.

## columns

The name is a column like the others and the row labels are hidden: a row label reacts to a
single click and cannot be sorted by its heading, a column can. The name cell is the key of a
row (name_of), so nothing depends on the order of the rows. The numbers are in the header for
the tests. A click selects the whole row, because a row is one synchronisation.

## MIN_NAME_WIDTH

The name column is fitted to the longest name shown, so that it is never clipped; the lower
bound keeps short names from leaving it needlessly narrow.

## device-path

A side on a phone or a paired computer is stored with the device's id and shown with its name
(PhoneDirDialog.md#display_path). Text typed into such a cell would be saved as it is shown
and no longer name the device, so the cell is read-only; the dialog changes it.

## double-click

On a cell that cannot be edited in place - name, status, a device path - a double click opens
the dialog, through the main window's edit command, as in the list and the tree. On the other
cells it starts the in-place editor, which is the grid's own answer and is left to it.

## right-click

The context menu acts on the row the grid cursor is in, so the cursor is moved to the row under
the pointer first. Skipping leaves the menu itself to GridWindow.

## selection-restored

Rebuilding rows from scratch drops any selection/cursor position; restore it by name so editing
(or deleting) an item doesn't force the user to re-click it before they can edit/delete it
again. select() does the same for the main window after the dialog renamed an item.

## copy-written-back

found is a copy; write it back under Config's lock. A cell edit cannot rename, so the name of
the copy is still the key.

## empty-source-or-target-rejected

SyncItemDialog disables its OK button while source/target are empty (on_update_ok_button); the
grid's inline cell edit has no such gate, so it must reject the same case explicitly instead of
silently saving it.

## status-column

The last column shows the item's status (ItemStatusView.md#item_status_view) and is read-only:
it reports, the other cells configure. refresh_status() updates it in place on the timer tick
of the main window, so an edit in progress in another cell is not disturbed.

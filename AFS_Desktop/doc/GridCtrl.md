# GridCtrl

Module comment for GridCtrl.h / GridCtrl.cpp.

## columns

The name is a column like the others and the row labels are hidden: a row label reacts to a
single click and cannot be sorted by its heading, a column can. The name cell is the key of a
row (name_of), so nothing depends on the order of the rows. The numbers are in the header for
the tests. A click selects the whole row, because a row is one synchronisation.

## sorting

A click on a heading sorts by that column: first ascending, then descending, the third click
gives back the order of the configuration, which is the order the synchronisations are worked
off in. Only the rows are sorted - the configuration is never reordered. The sort is stable, so
equal rows keep that order. Text columns compare what they show, without regard to case;
"Active" puts the switched-on ones first; the status sorts by urgency, problems first, instead
of by its wording. The mark is part of the heading text, because the grid draws its own sort
arrow only with native headings. A second click that follows quickly arrives as a double click and
must sort as well, or reversing the order would need a pause. The order holds through update(); the status column is not
re-sorted on the timer tick, rows that jump while the user reads them would be worse than an
order that is a moment old.

## MIN_NAME_WIDTH

The name column is fitted to the longest name shown, so that it is never clipped; the lower
bound keeps short names from leaving it needlessly narrow. Type and mode are short and fitted
to their text as well; source, target and status share the rest.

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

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

## filter

Only the rows are shown in which the text typed into the filter field (GridWindow.md) occurs -
in the name, the type, the mode, a path as it is shown, or the status - without regard to
case. As with sorting, only the display is narrowed; the passes run all synchronisations. The
status is matched as it is when the filter is set and not again on the timer tick, for the
reason given under sorting.

## remembered

The sorting and the widths the user gave to columns are kept in the program's settings
(wxConfig, group /Grid) and are back after a change of view and after a restart. A width is
stored when the user drags a column border, in device-independent pixels; a column sized that
way is left alone from then on - before, every resize of the window reset all widths. Columns
the user did not touch are laid out as before: name, type and mode fitted to their text,
source, target and status sharing what is left. A right click on a heading offers to give all
widths back to that automatism. A stored sorting column outside the columns there are - from
another version - counts as none.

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
the pointer first, on the cell that was clicked.

## context-menu

On a row: edit, switch on and off, open the source or the target folder, delete - what the
tree offers, with both folders because a row has both. Beside the rows only "new
synchronisation": a menu that acted on the row the cursor happens to be in would hit a row the
user did not point at. A menu asked for by keyboard has no position and belongs to the row the
cursor is in. The grid pops the menu up itself, so that it gets the two "open folder" commands;
the others go on to the main window, which asks the view what is selected. A folder on another
device cannot be shown by the file manager and is greyed out (LocalPresence.md#remote).

## drop

A folder or file dragged from the file manager onto the rows starts a new synchronisation with
it as the source, through the command the tree uses (Canvas.md#DropTarget). The table has no
side to drop on as the two trees have, and what a user drags in is what they want synchronised.
The target is on the area with the rows, which is a window of its own inside the grid. Only
the first entry counts; the dialog is opened later, from the event queue, because a modal
dialog inside the drop would keep the file manager waiting.

## several-rows

Several rows can be selected (Ctrl or Shift with a click, as the grid does by itself), to
switch them on or off or to delete them together. selected_names() gives them; with nothing
selected it is the row the cursor is in, so that a single row needs no selection. The main
window applies "active" and "delete" to all of them; editing and opening a folder need one row
and are greyed out otherwise. A right click on one of the selected rows keeps the selection - 
the menu is meant for all of them; on another row it selects that one. The cursor row decides
which way "active" switches.

## keys

Enter opens the dialog and Delete deletes after the question, as in the list and the tree.
While a cell is being edited both keys belong to the editor. Enter would otherwise only move
the cursor a row down.

## missing

A local folder that is not there is marked in its cell as in the tree: warning sign, "(not
found)" and the problem colour (LocalPresence.md). The mark is drawn by the renderer and is
not part of the cell's value: source and target can be edited in place, and a mark in the
value would be saved as part of the path. shown() is what the renderer draws. The colour is
set on the timer tick together with the status.

## selection-restored

Rebuilding rows from scratch drops any selection/cursor position; restore it by name so editing
(or deleting) an item doesn't force the user to re-click it before they can edit/delete it
again, for every selected row. select() does the same for the main window after the dialog renamed an item.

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

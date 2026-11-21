# GridCtrl

Module comment for GridCtrl.h / GridCtrl.cpp.

## MIN_ROW_LABEL_SIZE

Lower bound for the name column (the row label) so that short names do not leave it needlessly
narrow; longer names widen it beyond this through wxGRID_AUTOSIZE in add_data_items().

## row-label-alignment

wxGrid centres row labels by default; a name longer than the column then gets clipped on both
sides instead of staying readable from the start.

## autosize-row-label

Fits the name column to the longest name currently shown, so that it always stays fully visible
instead of being clipped.

## selection-restored

Rebuilding rows from scratch drops any selection/cursor position; restore it by name so editing
(or deleting) an item doesn't force the user to re-click it before they can edit/delete it
again.

## copy-written-back

found is a copy; write it back under Config's lock via the original name (the dialog may have
renamed it).

## empty-source-or-target-rejected

SyncItemDialog disables its OK button while source/target are empty (on_update_ok_button); the
grid's inline cell edit has no such gate, so it must reject the same case explicitly instead of
silently saving it.

## status-column

The last column shows the item's status (ItemStatusView.md#item_status_view) and is read-only:
it reports, the other cells configure. refresh_status() updates it in place on the timer tick
of the main window, so an edit in progress in another cell is not disturbed.

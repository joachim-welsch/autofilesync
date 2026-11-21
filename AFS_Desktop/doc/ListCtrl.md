# ListCtrl

Module comment for ListCtrl.h / ListCtrl.cpp.

## selection-restored

Rebuilding items from scratch drops any selection; restore it by name so editing an item doesn't
force the user to re-click it before they can edit/delete it again.

## copy-written-back

found is a copy; write it back under Config's lock via the original name (the dialog may have
renamed it).

## items-only

Only the items are cleared: ClearAll() also deletes the columns, and the name and status
columns are created once in the constructor.

## refresh_status

Fills the status column (ItemStatusView.md#item_status_view) without rebuilding the rows, so
the selection and the scroll position stay. Called on every timer tick of the main window
(MainWindow.md#refresh_item_status); a row whose text is unchanged is not touched, which keeps
the list from flickering.

## fit_columns

The name column fits the longest name, the status column its longest text. Refitted whenever a
status text changed, because an error line is much longer than "synchronised".

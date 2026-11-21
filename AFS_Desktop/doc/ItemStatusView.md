# ItemStatusView

Module comment for ItemStatusView.h / ItemStatusView.cpp.

## item_status_view

What the list and the grid both show for an item's status (ItemStatus.md#text), so the two
views cannot drift apart in wording or colour.

## colour

Red for an item whose last pass failed, the system's grey for one that is switched off, and no
colour of its own otherwise - the control then uses its default, which follows a dark theme.
The colour only supports the text; the text alone says everything.

## problem_names

The names of the items whose last pass failed, comma separated, for the tooltip of the icon in
the notification area (MainWindow.md#problems-in-task-bar). Empty when there is none.

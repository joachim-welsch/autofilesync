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

## node

What a node of the tree view says about the items it stands for: their names, and with
with_status each name followed by its status text. The colour is the problem colour as soon as
one item failed, and grey only if every item is switched off.

## symbol

A sign for the status, put in front of its text in the list: a tick for a pass that went
through, a warning sign for a side that could not be reached, a cross for errors, a circle for
"not yet synchronised" and a dash for switched off. With the sign the state can be told at a
glance and without the colour, which not everyone can tell apart.

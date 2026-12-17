# SplitterWindow

Module comment for SplitterWindow.h / SplitterWindow.cpp.

## get_selected

The name of the SyncItem both sides point at, empty if there is none (Canvas.md#selected_name).

## update

Rebuilding the trees drops the selection, so it is put back: the SyncItem that was selected, by
name, which also survives a changed path. Without one (deleted, or only a folder was selected)
the folder selected before is taken again, the source side first; the other side follows on its
own (Canvas.md#on_selection_changed).

## presence_

One watcher for both trees (LocalPresence.md). It is told the folders anew whenever the trees
are built, and lives as long as the tree view does.

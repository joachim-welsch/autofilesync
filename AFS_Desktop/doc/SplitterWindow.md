# SplitterWindow

Module comment for SplitterWindow.h / SplitterWindow.cpp.

## get_selected

The name of the SyncItem both sides point at, empty if there is none. Both sides are asked
because one node can stand for several items (Canvas.md#nodes_); only the pair is unambiguous.

## update

Rebuilding the trees drops the selection, so it is put back: the SyncItem that was selected, by
name, which also survives a changed path. Without one (deleted, or only a folder was selected)
the folder selected before is taken again, the source side first; the other side follows on its
own (Canvas.md#on_selection_changed).

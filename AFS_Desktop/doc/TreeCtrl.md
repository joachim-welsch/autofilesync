# TreeCtrl

Module comment for TreeCtrl.h / TreeCtrl.cpp.

## add_location

A node of the first level, one per place the paths lie in (Canvas.md#locations). The root above
them is hidden; it only exists because the control needs one. No folder image: a place is not a
folder, and its label starts with a symbol of its own.

## separator-detected-from-path

SSH paths ("account:/remote/...") and local Unix/macOS paths use '/' exclusively and never
contain '\'; only Windows local paths do. Detect from the actual path instead of hardcoding '\',
or every non-Windows path shows up as a single flat leaf instead of a folder hierarchy.

## empty-segments-removed

A leading/trailing/doubled separator (e.g. a Dir item's path ending in '/') otherwise produces
an empty segment, showing up as a spurious unnamed node in the tree.

## leading-separator-restored

A leaf's registered path must match the SyncItem's source()/target() verbatim (Config::find()
compares them for string equality to enable the tree view's context menu), so a leading
separator stripped from strs above has to be put back here - only the empty segments it produced
were the problem.

## prefixes

The path of every folder on the way to l, the shortest first and l itself last - the texts
Tree registers the nodes under.

## chains

A folder gets a node of its own only where something happens: where a SyncItem's path ends, or
where the paths part (kept, Canvas.md#kept_). The folders in between are written into the label
of the next node ("/home/anna/Dokumente" in place of three levels to open). shown is how much
of the path the nodes so far stand for; the label is what follows it. Below a place the
separator stays in the label, so a path reads as it is written; below a folder it is dropped.

## parents

Every item that has children, without the hidden root. Only these can be expanded or collapsed.

## folder

The path segment a node was created for. The label cannot be asked for it: on a SyncItem's node
it also carries the item's name and status (Canvas.md#refresh_status).

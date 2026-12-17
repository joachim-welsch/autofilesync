# Canvas

Module comment for Canvas.h / Canvas.cpp.

## select_path

Selects and scrolls to path's node if this side's tree has one for it. Returns false (and leaves
the selection untouched) if it doesn't.

## locations

The first level of the tree says where the paths lie: this computer first, then one node for
every server, cloud drive, phone and paired computer a SyncItem of this side uses, each with a
symbol. A phone or computer shows the name the user gave it; its path only carries a 32-digit
id. The node of a remote place is registered in Tree under the path's prefix ("name:"), so
TreeCtrl::add_branch() finds it as the first segment and hangs the folders below it; local
paths are started at local_. This computer is always there, so an empty configuration still
shows where a dropped folder or a new synchronisation goes.

## kept_

The folders that get a node of their own (TreeCtrl.md#chains): the end of every SyncItem's path
on this side, and every folder below which the paths part. It has to be known before the first
node is made, since a node cannot be moved once another path turns out to branch off above it.

## nodes_

The node of every SyncItem on this side, by the item's name and in the order of the
configuration. Several names may share one node (one folder saved to two places). The two sides
are matched through these names, not by comparing path texts: a path is not unique, and the
text registered in Tree differs from the item's own where add_branch() dropped a separator.

## selected_names

The SyncItems the selected node stands for; empty for a folder that is only on the way to one.

## on_selection_changed

Every change of the selection moves the other side along, whether it came from the mouse, the
keyboard or the program. The two sides therefore never point at different SyncItems, which
SplitterWindow::get_selected() relies on.

## follow

Selects the node of the first of names, or nothing if names is empty or unknown here. A
selection that already belongs to one of names stays: with one source saved to two targets the
user picks the target, and selecting the shared source must not jump back to the first one.
Returns whether a node of names is selected afterwards.

Nothing is cleared when no SyncItem is selected here anyway: the generic wxTreeCtrl (GTK)
selects its root as soon as nothing is selected, and clearing that again would send the two
sides back and forth without end.

## following_

Set while this side is changed by the program (follow(), update()), so that the selection
events this causes are not sent back to the other side.

## select_at

A right click does not select on every platform. The context menu acts on the selected
SyncItem, so the node under the pointer is selected first; a click beside all nodes clears both
sides, which disables the menu's entries instead of leaving them aimed at an item the user did
not point at.

## refresh_status

A SyncItem's node is bold and says after the folder which item it is; the source side adds the
status the list and the grid show (ItemStatusView.md#node). The status stands on one side only:
it can be a long line, and twice it would only push the folders apart. The colour is on both.
A label is only set when it changed, since this runs on every timer tick.

## on_item_tooltip

Name and status of a SyncItem's node on either side: a long status is cut off at the edge of a
narrow pane, and the target side does not show it at all. Bound to the control itself: the
generic wxTreeCtrl answers this event in its own table with "no tooltip", so it never reaches
the parent. Skipping leaves that answer in place for a plain folder. A missing folder is named first, for
the same reason: its mark stands behind a path that can be long.

## on_item_activated

A double click or the Return key on a SyncItem's node opens its dialog, as a double click does
in the list. On a plain folder the event is skipped, which leaves the control's own answer in
place: the folder opens or closes.

## on_key_down

The Delete key on a SyncItem's node deletes it after the same question as the menu entry. Any
other key, and Delete on a plain folder, stays with the control.

## request

Sends a menu command to the main window, which owns editing and deleting. Queued rather than
processed at once: the dialog would otherwise open in the middle of the control's own mouse or
key handling.

## selected_name

The SyncItem both sides point at, empty if there is none. Both sides are asked because one node
can stand for several items (nodes_); only the pair is unambiguous.

## fill_context_menu

The entries depend on what is selected, so that none of them is ever aimed at nothing: a
SyncItem's node offers what can be done with the item, a plain folder a new synchronisation
starting there, and a place or an empty tree a new synchronisation. Separate from
show_context_menu() because the native popup cannot be driven by a test.

## remote

Whether a path lies on another device, decided by the same rule that makes a SyncItem's side
remote. Such a folder cannot be shown by the file manager, so "open folder" is greyed out.

## folder_of_selection

The folder the file manager shall show: the selected path, or its folder for a SyncItem that
synchronises a single file.

## on_open_folder

The folder is looked up only now, not when the menu is built: on a drive that no longer
answers the lookup can take long, and that must not delay the menu.

## DropTarget

Takes files and folders dragged in from the file manager. Only the first one counts: each would
need a dialog of its own, and a row of dialogs after one drop is not what the user asked for.

## on_dropped

A folder or file dropped on this side starts a new synchronisation with it as this side's
path, the same way as the context menu's entry on a folder (MainWindow.md#on_new_sync_here). A
file dropped on the target side stands for its folder, since a target is where files go. The
command is queued to the parent, past on_new_sync_here(), which would replace the path by the
selected one - and queued at all because the dragging program waits until the drop returns.

## on_new_sync_here

Adds the folder and the side to the command and passes it on; the main window owns the dialog
but cannot tell which of the two trees the menu was opened in.

## missing

A local side that is not there - a deleted folder, a drive that is not plugged in - is marked
on its node with a warning sign, "(not found)" after the folder and the problem colour, on the
side it is missing on. LocalPresence finds it out in the background; local_paths() tells it
which folders this side has. Remote sides are left to the pass, which reports them through the
status: asking them would mean connecting.

## update

Builds the tree again from the configuration. Folders the user collapsed or expanded keep their
state by path; a folder that is new is expanded, so that every SyncItem can be seen at once. The selection is put back by
SplitterWindow::update(), which knows both sides.

## on_size

Lays heading_ and tree_ctrl_ out top-to-bottom. Bound to EVT_SIZE rather than done in an
overridden SetSize(): the splitter window resizes its panes through its own internal layout, not
through calls this class would see, and GetClientSize() only reports the final size once the
toolkit's own resize has actually settled.

## no-inline-rename

No wxTR_EDIT_LABELS: nothing binds EVT_TREE_BEGIN/END_LABEL_EDIT, and Tree::path() resolves by
wxTreeItemId, not label text, so an inline rename would just show a misleading label without
renaming anything.

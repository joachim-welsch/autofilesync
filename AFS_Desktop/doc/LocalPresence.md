# LocalPresence

Module comment for the module `afs_desktop.local_presence` (LocalPresence.cppm / LocalPresence.cpp).

## LocalPresence

Knows which local sides of the synchronisations are missing right now - a folder that was
deleted, a drive that is not plugged in - so the tree view can mark them before a pass finds
out. The file system is asked from a thread of its own: a drive that no longer answers can hold
such a question for minutes, and the window must not wait for it.

## check

What decides whether a side is there; the default is the rule a pass applies
(CheckPath.md#path_exists): a source has to exist, a target may still have to be created. A
test passes its own to answer without a file system.

## watch

The sides to keep an eye on, replacing the ones before. Given by the window, from the
configuration it shows; the thread never reads the configuration itself. A round that was
under way with the old sides is thrown away, the new ones are checked at once. Given the
synchronisations, their local sides are watched - what the list and the table show.

## missing

Whether the side was missing when it was last checked. False until the first check is through:
a side is only marked once it is known to be missing.

## state

Shared between the object and its thread and kept alive by both, since the thread is detached
and may outlive the object (end). The checks run without the lock, so missing() never waits
for the file system.

## end

Tells the thread to stop and gives it a moment to do so. It normally sleeps and ends at once;
if it is stuck in a question to a dead drive it is left behind and ends by itself when the
answer comes, touching nothing but the state it still owns.

## remote

Whether a path lies on another device, decided by the same rule that makes a SyncItem's side
remote. Such a side is not watched - asking it would mean connecting - and the file manager
cannot show it, so "open folder" is greyed out for it.

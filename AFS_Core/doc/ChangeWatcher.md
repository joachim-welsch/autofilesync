# ChangeWatcher

Module comment for the module `afs_core.change_watcher` (ChangeWatcher.cppm / ChangeWatcher.cpp).

## ChangeWatcher

Tells a continuous run that something changed in the local directories of an item, so that
the run can follow at once instead of scanning every tick (Synchronize.md#due). It records
only that a change happened and when - the pass finds out what - and it never decides
anything itself: the run reads the record, waits for the change to settle and clears it after
the pass. One watcher per run, all items in it, since the operating system's notification
handle is one per process on every platform and a thread per item would be waste.

## WatchedDir

One directory of one item, recursive for a tree item, flat for a directory item and for the
parent directory of a file item. The same item usually appears twice, once per side.

## watching

False for an item whose directories could not be watched - a missing path, a platform or
account limit, a file system that gives no notifications - from the start or later. The run
then treats the item as before, by its tick, and the log says so once (watching_unavailable),
which is the whole fallback: a watcher that cannot watch must never make a pass wait.

## clear

Forgets the recorded change if it is older than `before`; without `before` it forgets it in any
case. The run clears after its pass with the pass's start time, so that a change from during
the pass survives (Synchronize.md#due). Only the latest change is kept, so one event during
the pass is enough to keep the record.

## overflow

Every backend can lose events when too many arrive - inotify's queue overflows, FSEvents
reports "must scan subdirectories" or dropped events, ReadDirectoryChangesW returns with an
empty buffer. Lost events are reported as a change of every item (or of the item whose buffer
overflowed), so that a pass follows and finds what was missed; the ten-minute scan in
Synchronize catches the rest.

## root-directory-gone

inotify drops the watch of a directory that is deleted (IN_IGNORED). For a subdirectory of a
tree that is an ordinary change. For the directory the item itself names it is the end of
watching: a directory created again under the same name is a new one that nobody watches, so
the item is declared unwatched and the run goes back to its tick (#watching) instead of
waiting for events that can no longer come.

## test_report_overflow

The integration tests cannot make the kernel's queue overflow on demand - the backend thread
empties it faster than a test can fill it - so they report the overflow themselves and check
what follows from it.

## Backend

The platform part behind the one interface: a thread that blocks on the system's handle and
reports into the owner through changed() and lost(). Linux uses inotify, macOS FSEvents on a
serial dispatch queue (the queue's thread takes the place of the backend's own), Windows ReadDirectoryChangesW with overlapped I/O; a platform without one of
them gets a backend that declares every item unwatched.

## fsevents-paths

FSEvents reports resolved paths - /private/var/... for a directory given as /var/... - so the
watched directory is made canonical before the stream is created and before any path is
compared with it; a flat item compares the reported path and its parent with the directory,
which is the only way to tell "in the directory" from "below it", since a stream always
watches the whole tree. A reported directory may end in a slash, which the comparison drops
first. The stream is created only for a directory that exists, because
FSEventStreamCreate and FSEventStreamStart accept any path and would leave a missing one
"watched" with no event ever coming. Events from a few milliseconds before the start can
still be delivered after it, because fseventsd numbers them when it reads the kernel's queue,
not when they happen; the run does not mind, since its first pass clears the record anyway.

## fsevents-queue

All streams of a backend deliver on one serial dispatch queue, so their callbacks never run at
the same time. Stopping and invalidating a stream keeps new callbacks away, but one already on
the queue may still be running; the empty task the destructor waits for runs only after it, so
no callback reaches a stream or the owner once the backend is gone.

## inotify-per-directory

inotify watches single directories, not trees, so a tree item adds one watch per directory
at the start and one more for every directory that appears while watching (IN_CREATE or
IN_MOVED_TO with IN_ISDIR), from the thread that sees it appear. The tree is listed in full
before the first watch is added: listing a directory updates its access time, which a watch
on it or on its parent reports as IN_ATTRIB, and a watcher that reports a change the moment
it starts would trigger a pass for nothing. A directory that appears later is listed with its
parent's watch already in place; the extra event is harmless, since its creation was one. The kernel's limit on watches
(fs.inotify.max_user_watches) turns into "cannot be watched" for the item whose directory hits
it; the items already watched keep working.

## windows-wait-limit

WaitForMultipleObjects takes at most 64 handles, one of them the stop event, so a run with more
than 63 watched directories watches the first 63 and leaves the rest to their tick. Items are
directories here, not files, so the limit is far away for a user with a few synchronisations.

## available

Whether this build has a backend that watches at all; Synchronize does not create a watcher
without one, so the run stays what it was.

## cancel-before-free

The pending ReadDirectoryChangesW writes into the Watch's buffer and OVERLAPPED when it
completes, and a cancelled request completes too, only later. CancelIo would not even cancel
it: it reaches the requests of the calling thread, and the request was issued by the watcher
thread. CancelIoEx cancels it from any thread, and the wait for its result makes sure the
system is done with the memory before the Watch is freed. ERROR_NOT_FOUND means that nothing
was pending, so there is nothing to wait for.

## followed-links

An item that follows directory links (SyncBase.md#follows_links) reads files that lie behind
those links, so a change there is a change of the item. On Linux, where every directory has a
watch of its own, the linked directories are collected as well, with the guard the pass uses
(SymlinkUtil.md#LinkTrail), so a link back onto the way does not make the collecting run
without end. A watch set on a link's path watches the directory it leads to. A link to a
directory that appears later is noticed as a new entry that is no directory itself, so it is
asked what it leads to. The trail for a directory added later starts at that directory; a
link back above it is entered once and ends at the first directory met twice. The target tree
is no limit here: watching it twice costs nothing, the system keeps one watch per directory.

FSEvents on macOS and ReadDirectoryChangesW on Windows watch a tree as a whole and do not
enter links (directories_behind_links).

## directories_behind_links

Where the system watches a tree as a whole, a directory behind a link lies outside what is
watched. So for an item that follows links the tree is walked once when the watching starts,
with the guard against loops, and every directory a link leads to outside the tree is watched
as a tree of its own for the same item; a directory inside the tree is watched already. The
walk goes on behind each link, so a link behind a link is found, and each directory is named
once. A link that appears later is not watched until the watching starts again - the regular
full pass finds what changes behind it. On Windows every watched tree takes one of the 63
places a watcher has. The function runs on every platform and is tested on Linux; the call in
Synchronize::watch_items is compiled for macOS and Windows only and has never run there.

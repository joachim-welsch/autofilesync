# ItemStatus

Module comment for the module `afs_core.item_status` (ItemStatus.cppm / ItemStatus.cpp).

## ItemStatus

How the last pass of one synchronisation ended, kept in a small file per item so that the main
window can say for every item whether it is up to date. SyncItem's LastRun (SyncItem.md#LastRun)
holds the same outcome, but only in the memory of the process that ran the pass and on a clock
without a date: the passes of the background service and everything before the last program
start are invisible there. `last_success` is the last pass that reached both sides and reported
no error; it stays when later passes fail, because "not reachable" alone does not tell the user
how old the copy in the target is.

## wall-clock

Seconds of the system clock, not the steady clock that drives the sync cycle: the time has to
survive a restart and be the same in the GUI and in the service. A clock that was set back
makes a pass look as if it lay in the future; text() then says "just now" (#age).

## item_status

Free functions instead of a class: there is no state besides the files, and both processes
must see each other's result at once, so nothing is cached.

## directory

The subdirectory "status" next to the configuration file, where the background service finds
the files the GUI wrote and the other way round. Not the "state" directory of SyncState: its
files are the memory of a two-way item and are compared, moved and removed as such.
The test build uses a directory in the temp directory of the process instead, after the
pattern of SyncArbiter.md#TEST_SCOPE - on Windows the tests share the configuration directory
with the user, and a test must not make an installed program show the outcome of a test item.

## file_path

The sanitised item name (FileName.md#sanitized) as SyncState.md#sync_state_file_path uses it,
with "status" as the fallback.

## line-format

A first line that names the format, then one "key<TAB>value" line per field. Line breaks and
backslashes in a value are escaped, since an error text may carry both. Unknown keys are
ignored and a missing `last_success` means there never was one, so a later version can add a
field without making the files of this one unreadable.

## read

A missing file is the ordinary state of an item that has not run. A file that cannot be
understood is no status either, with one line in the log at info level: the next pass writes a
fresh one, and nothing depends on the old content.

## write

Written to a temporary file and renamed into place, so a reader never sees half a file. A
failure is logged at info level only and not reported to the user: it would be repeated with
every pass, and the synchronisation itself is not affected.

## record

Called after every real pass of an item (Synchronize.md#status-of-a-whole-pass). The previous
status is read first to carry `last_success` over.

## WRITE_INTERVAL

An item may pass every second. As long as the outcome is the same, the file is rewritten at
most once a minute - the text shows minutes at its finest. A changed outcome is written at
once, so a new error or a recovery shows with the next refresh of the window.

## MAX_ERROR_CHARS

The first error often carries two long paths. The list shows one line, so more than this is
never read; the full text is in the log.

## sides-must-match

The status notes the source and the target it was recorded for. After the user has pointed an
item to another target, the old "synchronised" would be a statement about a place the item no
longer writes to, so a status of other paths counts as none - also for `last_success`.

## kind

Inactive comes first: an item that is switched off is not a problem, whatever its last pass
found. Unreachable comes before Errors, because the pass that could not reach a side reports
that as its error and "not reachable" is the cause the user can act on.

## text

One line for the status column. An error line ends with the first error, so the reason can be
read without opening the log.

## age

"Just now" below a minute, then minutes, hours and days. Hours run up to 48, so that the days
always are at least two and the catalogues need no singular form.

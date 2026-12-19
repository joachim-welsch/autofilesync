# BinCleanup

Module comment for the module `afs_core.bin_cleanup` (BinCleanup.cppm / BinCleanup.cpp).

## bin_cleanup

Removes what has lain in the recycle bin for longer than the user wants to keep it
(Settings.md#recycle_bin_days_). Without it the bin only ever grows, and it usually lies on
the drive the synchronisation writes to.

## remove_older_than

The age counts from the deletion, which the name in the bin carries (Restore.md#deleted_at),
not from the file's write time: a file last changed years ago and deleted yesterday must stay.
A file without such a name was not put there by the program and is never removed. Returns how
many files went, for the log.

## run_if_due

Called by Synchronize after each real pass, in the GUI and in the background service alike -
whichever of them synchronises also cleans up, and the arbiter keeps the two from doing it at
once (SyncArbiter.md#SyncArbiter). Nothing happens while the delete mode is "permanent" (the
bin is not in use and the user may keep it as an archive) or while no period is set.

## INTERVAL

A pass may run every second, and listing a large bin takes time. Once an hour is far finer
than a period given in days; the first pass after a program start cleans up at once.

# SyncProgress

Module comment for the module `afs_core.sync_progress` (SyncProgress.cppm / SyncProgress.cpp).

## SyncProgress

What a synchronisation is doing right now, for whoever shows it: one lane per item under way
and the number of files that are done. The items write from their own threads
(Synchronize.md#parallel-pass), the progress dialog reads on its timer. It replaces the
single "latest message" the engine kept while only one item could run: with several items the
latest message is whichever item spoke last, and the dialog jumped between them.

Everything but the bytes of the current file is guarded by one mutex. An item takes it once
per file and the dialog ten times a second, so nothing waits for it.

## ActiveFile

An item under way: its lane, its name, the file it is at - empty until it reaches its first
one - with the file's size and the bytes copied so far.

## lanes

A lane is one line of the progress dialog. The lowest free lane is given out and a freed one
is used again, so the lines stay where they are while items come and go, and with one item
at a time everything happens in lane 0. There are as many lanes as there can be workers at
most (ParallelSync.md#max_workers, checked where Synchronize is compiled). An item that
finds none gets NO_LANE: every call takes that and does nothing, except that close() still
counts the files.

## file

The item has reached a file: its name, its size and how many files the item had handled
before it. The bytes start at zero again. A message without a name - the comparison of two
files reports its size that way - keeps the name that was shown.

## copied

The bytes of the current file, stored after every block. An atomic outside the mutex: this
is the one call that happens a thousand times per gigabyte. A reader may see the bytes of
the last block of one file next to the name of the next for one reading; the bar is clamped
to the file's size and corrects itself with the next block.

## files_done

The files the bar counts as finished: those of the items that are done, plus what each item
under way had handled before its current file. close() adds an item's files and frees its
lane under the same lock, so that no reading falls between the two and sees the item's files
neither here nor there - the number never goes back.

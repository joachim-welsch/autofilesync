# Generations

Module comment for the module `afs_core.generations` (Generations.cppm / Generations.cpp).

## generations

The names of the earlier versions the father-son principle keeps beside a target,
"<name>.bak.<n>" (SyncBase.md#father_son_backup): which number the next one gets and which ones
are surplus once the item limits them (SyncItem.md#max_generations_). One place for both,
because the two only work together - a limit that removes the lowest numbers relies on the
numbering never going back. Used for replaced files (SyncFile.md#move_file_to_backup) and for
replaced links (SyncLink.md#park), locally and on a server.

## siblings

The names in the directory of the file, read once: locally from the file system, on a server
from one listing. Asking for each candidate name instead costs a round trip per generation on
a server, and it cannot find the highest number when lower ones are missing.

## numbers

Only "<the file's own name>.bak.<digits>" counts. "alt-a.txt.bak.1" belongs to another file,
"a.txt.bak.x" is a file of the user. More than MAX_DIGITS digits cannot be a number this
program gave and would not fit the integer.

## next

One more than the highest number in use, not the first free one. The two are the same as long
as no generation is missing; once a limit has removed the oldest, the first free number would
be the lowest again and the newest version would look like the oldest - and be the next one
removed.

## surplus

The generations beyond the newest `keep`, oldest first. No limit (0) and a file with no more
than `keep` generations have none.

## prune

Removes the surplus for good, not into the recycle bin: these are versions the user asked not
to keep, and the bin would only move the pile. Called right after a new generation was made.
A generation that cannot be removed is a warning in the log and is tried again later - the
copy itself is not held up for it.

## prune_target

Trims every pile in the target of an item to its limit, so that a limit set today also frees
the space taken by files that never change again; prune() alone reaches a file only when it
is next replaced. Only what the item synchronises is touched: names the wildcard leaves out
and excluded files and directories keep their ".bak" files, a directory item does not go below
its directory, and a file item looks at its one file - under the name of the source file when
the target names a directory, and under the target's own name otherwise. Directory links are
not entered. A generation whose file is gone from the target is still a version the user may
want back, so the newest of them stay as well. Returns how many were removed, and stops
between directories when asked to.

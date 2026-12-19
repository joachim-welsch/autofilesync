# RestoreTree

Module comment for the module `afs_core.restore_tree` (RestoreTree.cppm / RestoreTree.cpp).

## restore_tree

Brings a whole encrypted target back as readable files: what the user needs after losing the
source, or on a new computer. Restoring single files and versions is Restore.md; this is the
other end of TargetEncryption.md. Nothing in the encrypted folder is changed.

## TreeRestoreResult

What happened, in numbers the dialog can show: files decrypted, plain files copied, files
already present in the destination, earlier versions left out, and failures. `refusal` is set
instead when nothing was started. Complete means nothing failed and nobody stopped it.

## run

The encrypted folder may be local or on a server ("account:/path", as an item's target is
written). Runs on the caller's thread with a stop flag of its own
(Synchronize.md#StopOverride), so it can run while a synchronisation is running or stopped.

## refusal

Not started without a secret key on this machine, without the encrypted folder, or when one
local folder lies inside the other - restoring into the target would mix readable files into
it, and the next pass would treat them as the target's.

## Walk

Goes through the folder directory by directory, without recursion, and creates each directory
in the destination, empty ones included. Directory links are not entered and links are not
restored: an encrypted target holds none the program made.

## left-out

Leftovers of an interrupted upload (".afs-part") and of an interrupted restoring are not
files of the target. Earlier versions (".bak.<n>") are left out unless asked for: the user
wants the folder as it was, not a folder with five copies of every file. A file that already
exists in the destination is never replaced - the destination may be a folder the user has
been working in - and is counted, so the summary says why it was not restored.

## fetched

A file on a server is downloaded to a scratch file first and decrypted from there, the same
way an upload goes through one (SyncFile.md#encrypted-copy). The scratch file is removed in
every case.

## restore_file

A file one of this machine's keys opens is decrypted. A file that is not encrypted at all is
copied as it is, so a target that was only partly encrypted still comes back whole. An
encrypted file no key opens, or a damaged one, is a failure and is not written: an unreadable
file among the restored ones would pass for a restored one.

## restoring-suffix

Each file is written under a temporary name beside its place and renamed when it is whole. A
crash in between therefore leaves no file that the next run would count as already present
and skip.

## time

The restored file gets the time of the encrypted one, which is the time of the original
(SyncFile.md#encrypted-copy), so a later synchronisation finds nothing to copy.

## unlistable

A directory on a server that lists as empty is asked once more whether it is a directory at
all: a failed listing also looks empty, and it must count as a failure instead of as nothing
to restore.

## failures

Every failure is counted and logged; the first twenty are kept for the dialog, which is as
many as anyone reads.

# FileDifferenceTests

Module comment for FileDifferenceTests.cpp.

## FileDifferenceSshTest

Registers an SSH account whose host name can never resolve (RFC 2606 reserves the ".invalid" TLD
for exactly this), so every connection attempt fails fast and deterministically without
depending on a real SSH server - this exercises the same failure path as a genuine
"SSH-Verbindungsfehler" (Fehler 2) portably, in any environment.

## UnreachableSshSourceIsNotReportedAsSourceNotExists

Regression test for Fehler 2: read_ssh_file_info() returns false on a connection/auth failure
(invalid host, timeout, wrong credentials) without ever setting drive_mounted=false, so
FileDifference cannot tell "the SSH source is unreachable" apart from "the source file was
genuinely deleted" (Result::SourceNotExits) - the latter is exactly what SyncFile treats as safe
to act on when delete_in_target() is enabled.

## UnreachableSshSourceDoesNotDeleteExistingTarget

Same defect, but asserting the actual user-visible consequence: with delete_in_target enabled, a
transient SSH failure on the source side must not delete the (perfectly intact) destination
file.

## TwoWaySyncContentComparisonTest

Local-filesystem fixture for Fehler 5: content-only comparison cannot tell which side changed,
only that they differ. With two-way sync, blindly reporting SourceModified silently discards a
destination-only edit; the fix falls back to mtime as a tie-breaker, but only when two_way_sync
is set, since one-way sync must keep always reporting SourceModified (SyncFile does not act on
DestModified there unless copy_when_target_newer() is set, so anything else would stop the file
from syncing at all).

## references-must-outlive

FileDifference stores source/dest as references: they must outlive fd(), so bind them to stable
named locals rather than passing temporaries.

## one-way-keeps-sourcemodified

Destination is newer, but this is one-way sync (two_way_sync defaults to false): must keep
reporting SourceModified, or SyncFile would stop syncing this file entirely (see class comment
above).

## TwoWaySyncPreservesNewerDestinationEditInsteadOfOverwritingIt

End-to-end version of the first test: with the destination genuinely newer, two-way sync must
copy destination -> source, preserving the edit, instead of silently overwriting the destination
with the older source content.

## DestSizeIsReadEvenWhenSourceIsMissing

Fehler 1/round 7 follow-up: FileDifference's "else if" short-circuited the destination read
entirely whenever the source was missing, so dest_size() silently stayed at 0 for a
SourceNotExits result - even though the destination file genuinely exists with real content.
copy_dest_to_source() only fires when fd.dest_size() > 0, so two_way_sync picking up a file that
exists only in the destination silently did nothing (logged "Leere Zieldatei wurde nicht
kopiert" for a file that was never actually empty).

## TwoWaySyncReportsAConflictWhenOnlyTheContentDiffers

Same time, same size, different content: two-way sync cannot tell which side
holds the newer edit, so neither SourceModified nor DestModified is acceptable.

## OneWaySyncKnowsNoContentConflict

One-way sync has a defined direction; the same pair of files still means that
the source goes to the target.

## time-tolerance

Write times that differ by no more than the configured tolerance count as equal, in both
directions: the target file system may store the time more coarsely than the source (NTFS
rounds to 100 ns, exFAT to 10 ms, FAT32 to 2 s), so a copy carries a time slightly before its
original and was sent again on every pass. The tolerance is a value of the item, so a
tolerance of 0 still gives the exact comparison, and a two-way sync does not read a difference
inside the tolerance as "the other side is newer" either - that pair is a content conflict.

## ThreeWayTest

Both sides start out identical and the base is read off the disk, so every test only has to
make one change and ask what the comparison says with the base and what it says without
(FileDifference.md#three-way). Ages of one and two hours keep the write times apart by far
more than the tolerance, with the content criterion off so that only metadata decides.

## TheChangedSideIsTheModifiedOneWhateverTheTimesSay

The source is rewritten with an older write time than the target's: the plain comparison
calls the target newer, the three-way comparison sees that the target still matches the base
and the source does not.

## BothChangedIsAConflictUnlessTheyAgree

Both sides changed since the base: a conflict while they differ from each other, Equal once
they agree (FileDifference.md#both-changed-alike).

## AFileInAMissingDirectoryCountsAsMissing

A directory deleted on one side takes its files with it, and SyncTree asks about each of them
(SyncTree.md#DirState). The answer has to be the one for a missing file, or a deleted
directory would be copied back instead of deleted on the other side. Whether the root of the
item itself is gone is not decided here (Synchronize.md#vanished-target).

## AFileBehindALockedDirectoryIsNotReadableAndNeverMissing

The file cannot be asked for, so nothing is known about it. Every result that stands for
"missing" leads to an action - a copy, a copy back, or with "delete in target" and with a state
a deletion - and none of them is right here. The combinations with a missing file on the other
side are the dangerous ones: the readable side must not decide alone.

## ContentOfAFileThatDoesNotOpenIsNotReadableAndNeverDifferent

Both files are the same and the comparison is by content, which has to open them. One of them
does not open - without read permission here, locked by another program on Windows. That used
to count as "the contents differ" and became SourceModified, DestModified or a content
conflict, each of which copies or renames. It is a side that cannot be read
(FileDifference.md#not-readable), for one-way and two-way items, with and without a base.

## no-account

A remote path whose account was deleted, one that starts with the colon and one without a
colon cannot be asked at all. On either side that is a side that is not there to be read,
never a file that was deleted (FileDifference.md#ssh-error-is-not-absence): "source absent"
would let a mirroring item remove the target.

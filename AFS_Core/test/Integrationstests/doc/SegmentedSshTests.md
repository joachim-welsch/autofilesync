# SegmentedSshTests

Module comment for the tests of transfers in segments over SFTP (SegmentedSshTests.cpp).

## SegmentedSshTest

Synchronises between a local folder and the SSH test server, with two workers so that an item
can call a helper (Synchronize.md#stream-helpers). Both sides lie on this machine
(SyncSshToSshTests.md#both-sides-on-disk), so the tests read the server's side directly.
Configuration, policy and the folders are put back as they were found. The tests run in the
libssh build only; the libssh2 build for Windows does not transfer in segments yet.

## small-segments

The policy of the tests (ParallelSync.md#segment_policy): 64 KiB per segment, segments from
256 KiB on, no minimum time. With the real thresholds a test would need a file of 64 MiB and a
line on which it takes half a minute.

## slowed-down

A megabyte over the loopback is through before a helper has logged in. The transfer limit
holds the copy back for about two seconds, and since the policy of the tests carries no limit
of its own, the helper is still called.

## patterned

Content in which every position differs from its neighbours near and far, so a segment that
landed at the wrong place, twice or not at all shows in the comparison.

## intact

A file of sixteen segments and a rest arrives byte for byte in either direction, at least one
segment was moved by a helper, no part file is left, and an upload keeps the time.

## one-piece

Below the minimum size, and with one item at a time, a file goes in one piece as before.

## account-bound

Two items on the same account use both connections the account bears (ParallelSync.md#admits).
Their files still go in segments, but no helper may open a third connection.

## in-place

On an ordinary server an upload in segments writes into the file that is there
(SyncFileSsh.md#segmented-upload): the file on the server is the same file afterwards - the
same inode, which the test can read because the server's side lies on this machine - with the
new content.

## stop

A stop in the middle of an upload in place: the half file is cleared away, as after an upload
in one piece, and no part file exists.

## stop-pinned

The same stop on an account with a pinned host key, which is written through a part file
(SyncFileSsh.md#part-files): the part file is gone and the old file stands as it was
(SyncFileSsh.md#target-kept). Before the fix the old file was removed as if it were the
half-written copy. The key is the one the test server presents.

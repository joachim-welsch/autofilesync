# SegmentedSshTests

Module comment for the tests of transfers in segments over SFTP (SegmentedSshTests.cpp).

## SegmentedSshTest

Synchronises between a local folder and the SSH test server, with two workers so that an item
can call a helper (Synchronize.md#stream-helpers). Both sides lie on this machine
(SyncSshToSshTests.md#both-sides-on-disk), so the tests read the server's side directly.
Configuration, policy and the folders are put back as they were found. The tests run in the
libssh build only: they read the server's side from the local disk and by inode.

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

On an ordinary server an upload or a copy between servers in segments writes into the file that is there
(SyncFileSsh.md#segmented-upload): the file on the server is the same file afterwards - the
same inode, which the test can read because the server's side lies on this machine - with the
new content.

## stop

A stop in the middle of an upload or of a copy between servers, written in place: the half
file is cleared away, as after a copy in one piece, and no part file exists.

## server-to-server

Source and target are two folders on the test server, made by the test and opened to the SSH
user. A file of sixteen segments and a rest arrives byte for byte with its time, and a helper
moved at least one segment (SyncFileSsh.md#relay).

## both-accounts

A second account for the same server is the target of a copy between servers and of an
upload that runs beside it, so the target account is full while the source account has room.
No helper may be called: it would need a connection on both (SyncFileSsh.md#relay-accounts).

## stop-pinned

The same stop on an account with a pinned host key, which is written through a part file
(SyncFileSsh.md#part-files): the part file is gone and the old file stands as it was
(SyncFileSsh.md#target-kept). Before the fix the old file was removed as if it were the
half-written copy. The key is the one the test server presents.

## broken-line

The account leads through the fault proxy (WebDavTestServer.md#SshFaultProxy), which ends
every connection - the helpers' as well - after 700 kB of a 2 MB file. The transfer has
begun in segments by then and cannot finish: the file that was there stays as it was, and
the next pass, with the line whole again, brings the new one and leaves no part file.

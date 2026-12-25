# SyncSshFailureTests

Module comment for SyncSshFailureTests.cpp.

Failures on a server that answers: the unreachable server has its tests
(SyncDirTests, CheckPathTests), these are about a server that is there and refuses one
operation. They need the SSH test server (SSH_TESTS_README.md) and rely on its user being
another one than the user who runs the tests - the refusals are plain file permissions between
the two.

## SyncSshFailureTest

One directory the test user owns, below the temp directory the SSH user can reach. "lokal" is
the local side, "server" the side that is addressed through the account.

## pinned-account

The same server under a second account that carries its host key. A pinned host key is what
makes a copy go through a part file (SyncFileSsh.md#part-files); the key is fetched from the
server at the start of each test.

## listing-refused

Mode 711: the SSH user may enter the directory and look up a name in it, but not list it. That
is the state in which the listing fails while every single file can still be found.

## UnlistableRemoteSourceDirIsReportedAndDeletesNothingItStillHas

With "delete in target" an empty listing looks dangerous. It is not - a target-only file is
deleted only after its own source file was looked up - and the test pins that: the file that
exists on both sides stays. What was wrong is that such a run counted as clean although it
could not see a single source file (SyncFileSsh.md#listing-failure-is-reported).

## sticky-directory

Mode 1777, like /tmp: the SSH user may create files but may neither remove nor replace the
file of another user. The part file can be written; putting it in place of the old file fails.

## PartFileThatCannotReplaceTheTargetLeavesTheOldFile

The last step of a copy through a part file fails. The old file must be untouched, the part
file must be gone, and the run must count as failed.

## RemoteFileAndDirectoryThatCannotBeRemovedNameTheirReason

The server directory belongs to the user running the tests and gives the SSH user no write
permission, so the server refuses both removals. The mirror's deletion is reported with the
remote file and "permission denied" instead of only "deleting failed", and the removal of an
empty directory gives the same reason (SyncFileSsh.md#removal-refusal).

## TimeAndRightsTheServerWouldNotSetAreReportedAndTheCopyStays

The file on the server belongs to the user who runs the tests and is writable for everyone,
so the SSH test user can overwrite it but may set neither its time nor its rights - a real
refusal by the system, no injected one. The new content is there and counts as a copy, and
the pass reports both, each with the path the user configured
(SyncFileSsh.md#unkept-is-reported). Skipped where the SSH test user owns the file, because
then nothing is refused.

## AnUploadWhoseTimeAndRightsWereSetReportsNothing

The counterpart: a file the SSH user creates is its own, time and rights are set, and the
report stays empty - the new errors must not appear on an ordinary upload.

## TheServerTellsTheRoomAFileHasAndCountsTheFileItReplaces

The server is this machine, so its answer can be held against the local one: the room for a
new file is what the drive has available, the room for a file that overwrites one of 32
mebibytes is that much more, and it is not more when the old file stays (generation
principle) or the copy goes through a part file (the pinned account). Other programs write to
the disk meanwhile, so the local room is taken right before and right after each question and
the answer has to lie between the two, give or take eight mebibytes. One local value for all
four questions failed as soon as something else wrote more than that during the test.

## AnUploadTheServerHasNoRoomForIsNotTriedAndTheOldFileStays

The server is said to have five bytes. The upload used to empty the old file, fail and
remove the rest; now it is not started, the old content is still on the server and the
report has the shortage, named as the server's (SyncFile.md#disk-full-on-a-server).

## ARefusedLoginIsNamedOnceAndEndsTheItem

An account with a wrong password: listing a directory through it is one error that names the
refused login and the skipped rest, and the pass is abandoned (SyncFileSsh.md#failure-reason,
CopyLog.md#reach). The test logs in wrongly exactly once. An OpenSSH server counts refused
logins against the address they come from and drops its connections for a while once they
add up - a first version of this test, with one attempt per file and directory level, locked
the whole test run out of the server.

## AHostThatCannotBeResolvedOrDoesNotListenIsToldApart

A name under ".invalid", which no resolver knows, is NetworkUnavailable; a port nobody
listens on is ServerUnreachable (SftpConnection.md#connect-refusal). Listing a directory of
the second is an error with that reason and abandons the pass. The third case, a connect
that runs into the timeout, needs an address that swallows packets and is not tested here.

## another_key_than_the_servers

The line of the server's own host key with one character of the key changed: the type still
fits, the key does not, which is what a pinned key meets when the server was replaced or
someone stands in between.

## AServerThatShowsAnotherKeyThanThePinnedOneIsNotTrustedAndEndsTheItem

An account that pins another key than the server shows: listing a directory through it is
one error that names the untrusted server and the skipped rest, the pass is abandoned
(CopyLog.md#reach), and a removal answers the same reason. The account carries a wrong
password, and the error is not the refused login: the key is judged before anything is sent.

## AnItemWhoseServerIsNotTrustedIsReportedEvenWithoutTheWarning

One pass of the real Synchronize for an item that does not warn when its target is away: an
untrusted server is no such absence, so the entry warns all the same and carries the reason
(Synchronize.md#unreachable-reason).

## AnItemThatCannotBeReachedSaysWhy

One pass of the real Synchronize for an item whose server name does not resolve: the entry
for the unreachable item carries the reason in brackets (Synchronize.md#unreachable-reason).
That a refused login is reported whatever the item says about warnings is not tested - it
would cost a second wrong login per run (ARefusedLoginIsNamedOnceAndEndsTheItem).

## AnUploadTheServerRefusesNamesTheReason

Two files for a server directory the SSH test user may not write to: each is "copy failed"
with "permission denied" in brackets, and the pass goes on to the second - a missing right
concerns the file, not the server.

## AnUploadThatArrivedWithAnotherSizeIsAFailedCopy

Right after the upload the file on the server is replaced by a shorter one. An upload that
reported no error used to count whatever lay there; now the size is asked for, the copy is
a FileSizeMismatch and the file is removed like a half-written one
(SyncFile.md#copy-verified).

## ASourceChangedDuringAnUploadIsReportedAndTheCopyStays

The local source is rewritten right after the upload, as if it had still been written to.
The pass reports SourceFileChanged and counts no copy, and what arrived on the server stays
(SyncFile.md#torn-copy-on-a-server).

## ALinkTheServerRefusesForLackOfRightsIsNotTakenForAServerWithoutLinks

The server directory belongs to the user who runs the tests, so the SSH test user may not
create anything in it: the link is refused with "permission denied", which used to count as
"this server has no links" and was a warning only. It is PermissionDenied now, and the
probe file left nothing behind (SyncFileSsh.md#links-refused). In a subdirectory open to
everyone the same request creates the link. The other outcome of the probe - a drive that
takes files but no links - needs a FAT drive on the server and is not tested.

## ALinkWhoseServerSideCannotBeAskedIsReported

A directory on the server the SSH test user may not look into: the question about the link
in it fails, and the pair is an error instead of nothing at all (SyncLink.md#unasked).
SyncLink is run by itself, since a directory pass would already stop at the directory.

## read_only_mount

The SSH test server is this machine, so a file system that is mounted read-only here is one
on the server: the first "ro" entry of /proc/self/mounts that holds a file everyone may read
(a snap image, most often). That makes these the tests against a real write protection,
which the local ones cannot have (ReadOnlyFilesystemTests.md#ReadOnly). Skipped where
nothing is mounted read-only.

## AReadOnlyFilesystemOfTheServerIsRecognizedAndNamedForARefusedRemoval

The server says "read-only" for the mount and for a path below it that does not exist, and
not for the test's own directory. Removing a file of the mount is refused by the system
itself - nothing can be lost - and the refusal carries the reason, although the server only
answers "failure"; a link that was to be created there is refused with the same reason.

## AReadOnlyTargetOnTheServerIsOneErrorOfThePass

One pass of the real Synchronize with a target below the mount: one error that names the
target as read-only, where the pass used to fail at creating the directory with no reason.
The item is added to and taken out of the configuration by name, since the fixture's
accounts live there too.

## ACopyRefusedByAReadOnlyServerNamesTheReasonAndAbandonsTheItem

The sync classes run without the check before the pass, which stands for a server that
turns read-only in the middle of one. Three files for a directory of the mount: the first
copy fails, its error names the write protection and the skipped rest, and the other two are
not tried. The wildcard keeps the pass to the test's own names in a directory that is not
the test's. The server is said to have room, so that the copy is really tried: the
mount itself reports none, which the check before an upload would find first.

## ADirectoryRefusedByAReadOnlyServerNamesTheReason

The same for a target directory that would have to be created below the mount.

## AReadOnlyServerWithoutRoomIsCalledReadOnlyAndNotFull

The read-only mount has no room either, which the check before an upload finds first. The
error must be the write protection, with the rest of the item skipped, and not "disk full"
(SyncFile.md#no-room-on-a-read-only-drive).

## ACopyThatNeverReachedTheTargetLeavesTheOldFile

The file on the server belongs to another user than the SSH user and is read-only, in a
folder everybody may write to: the upload cannot open it, but a removal would succeed. The
old file must stay (SyncFileSsh.md#target-kept); before the fix it was removed as if it were
a half-written copy. Skipped when the SSH user owns the test's files.

## SshBrokenLineTest

Two accounts for the same SSH test server: one straight to it, one through the fault proxy
(WebDavTestServer.md#SshFaultProxy), which ends the connection when `tell()` orders it -
after so many bytes to the server or from it, and for good until it is healed. Both pin the
server's key, so no known_hosts file learns the proxy's port. The directory on the server is
created and removed through SSH, as the SSH user owns it; what stands there is asked through
the straight account, which the proxy cannot disturb.

## broken-upload

The line breaks after 1 MB of a 3 MB file that replaces a 2 MB one. The pass names the lost
connection for that file, and the server still has the old file in full: the new one goes
through a part file. The part file may stay - there is no line to remove it over - and the
next pass delivers the file and leaves nothing beside it.

## broken-download

The same from the server: the local file keeps its old content, no part of the new one is
left in the folder, and the next pass brings the whole file.

## broken-between-servers

Source and target are the same server under two accounts, and only the line to the target
breaks. Nothing stands under the target's name until the next pass has copied all of it.

## broken-listing

Three hundred files are on both sides and the item deletes in the target what the source
has no more. The line breaks while the server is still listing them. A list that broke off
is an error and proves no deletion: every local file stays.

## server-stays-away

Four files of 1 MB; after 1.5 MB the server is gone and stays gone. The pass is not
successful and delivers less than all. Healed, the next pass brings the rest, every file in
full and none twice. How many errors the first pass names is left open here: the files that
come after the break meet a server that does not answer.

## gone-during-comparisons

Sixty files are on both sides, the last twenty have changed. The server leaves while the
files are being compared and stays away. The pass is not successful, says that the
remaining files were skipped and names at most two errors - the file in flight and the
server - instead of none. Healed, the next pass delivers what is left.

## unverified-copy

The server leaves right after a copy, before the second look at the file. The error names
the lost connection, not a wrong size (upload) or a changed source (download). After the
upload the file is on the server in full and the next pass has nothing to do; after the
download the old local file is back and the next pass brings the new one.

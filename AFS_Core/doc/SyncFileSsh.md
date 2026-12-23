# SyncFileSsh

Module comment for the module `afs_core.sync_file_ssh` (SyncFileSsh.cppm / SyncFileSsh.cpp).

## ssh_is_directory_call_count

Counts real SSH directory checks (each one is a full connect), so tests can verify Synchronize's
per-target cache actually avoids reconnecting.

## short-write

SFTP write calls may legitimately write fewer bytes than requested (short write); only a
negative return is an error. Treating a short write as failure made large uploads abort
sporadically.

## connect_to

Resolves "account:/path", connects - or shares the pass's session, see
SftpConnection.md#SshSessionScope - and returns the remote part of the path

## unreachable-is-a-warning

A host that cannot be reached is an expected state, not an error - see
SftpConnection.md#SshUnreachable.

## readdir-eof-vs-error

sftp_readdir returns NULL for both EOF and error - only sftp_dir_eof tells them apart. A
connection dropped mid-listing must not pass off the partial listing silently as the complete
directory.

## listing-failure-is-reported

A remote directory that cannot be opened or read to its end yields no entries or too few, and
the pass then copies nothing or too little from it. That must count as a failed run in the
proof and the last-run record, like an unreadable local directory does - logging alone left
the run looking clean. Nothing is deleted on the strength of such a listing: a target-only
file is only removed after its own source file was looked up and found missing. A listing
that failed because the server could not be reached used to be a line in the log only; it is
reported with that reason now, which ends the item's pass (CopyLog.md#reach).

## transfer-keeps-the-modification-time

A transfer carries the modification time of the file it copies, in every direction: the upload
stamps the remote copy with sftp_setstat(), the download stamps the local one, and a remote to
remote copy passes the source's time on. Without it a remote copy always looked newer than the
original it came from, which makes every comparison by time over SSH useless - see
FileDifference.md#ssh-content-fallback.

The stamp happens after the handle of the written file is closed: a server that updates the
modification time when it closes the file would otherwise overwrite it again. A failed stamp
leaves the result at OK - the file itself arrived, and a failed copy would make the caller
restore its backup over a perfectly good one - but it is reported (unkept-is-reported).

## unkept-is-reported

A time or rights the server would not set used to stand in the log only. The time matters
beyond itself: the copy bears the moment of the upload, looks newer than its original to
every comparison by time, and is copied again by the next pass - for good, and without the
report ever saying why. So both are errors of the pass, one line each with the file as the
user knows it, while the copy stays and counts. They are reported once the file is in its
place: a part file that could not be published is a failed copy and has nothing else to
say. Most often the cause is a file on the server that belongs to another user - it can be
written when its rights allow, but only its owner may set its time and rights. The Windows
backend sets no rights on an upload and reports the time only.

## copy-from-ssh-keeps-the-permissions

A copy from an SSH source takes over the permissions of the source, to a local
target as well as to another SSH target. The local file used to get the default
of the process, so a file that was private on the server (rw-------) became
readable for everybody on arrival. Only the nine permission bits: setuid, setgid
and sticky are not carried over, a synchronisation must not hand out such
rights. Set before the time, and like the time after the file is closed and
without touching the result - the file itself arrived. Windows keeps its
behaviour: POSIX permissions have no counterpart there.

## upload-keeps-the-permissions

The other direction: a file uploaded from a local source used to arrive as rw------- for the
SSH user, whatever the source had - a script lost its execute bit, a shared document its group
read. The upload now carries the source's nine permission bits over like the download does,
through the same keep_remote_permissions() (so the owner keeps write, see below). Only on Unix:
a Windows source has no POSIX bits, and the libssh2 branch leaves the remote default.

## remote-target-stays-writable

A remote target is overwritten in place the next time the source changes, which
a target without write permission would refuse. The owner therefore always keeps
the right to write. A local target needs no such exception: SyncFile moves the
old file aside and the download creates a new one. A remote target under the father-son
principle is moved aside the same way (SyncFile.md#remote-father-son); every other one is
overwritten in place. A target that lost its write bit by other means is handled below.

## read-only-target-made-writable

The local counterpart is SyncFile::pre_copy(), which gives the owner all rights before the
copy. Doing the same up front over SFTP would cost a stat and a setstat per file for a case
that is rare, since AFS keeps its own targets writable (above). So the open for writing is
tried first, and only a permission-denied answer leads to the setstat with the owner's write
bit and a second open. The permission check reads the file's own bits, so a denial that comes
from the directory keeps failing on the second open and is reported as before. In the libssh2
branch the SFTP status is only meaningful after a protocol error, hence the errno check first.

## ssh_rmdir

Removes an empty remote directory, for a directory whose files a two-way sync deleted because
the other side dropped it (SyncBase.md#remove_dir_if_empty). SFTP refuses a directory that is
not empty, so the caller checks first and nothing with content is ever removed here. In the
libssh2 build the connection dance of ssh_remove_file() is shared, since only the final SFTP
call differs.

## removal-refusal

ssh_remove_file() and ssh_rmdir() with the reason for a failure, for the report of a deletion
(SyncBase.md#deleted): FileNotExist when the server says the entry is not there - which the
caller takes for done (SyncBase.md#already-gone) and which is therefore no error line in the
log -, PermissionDenied when the server refuses, ReadOnlyFilesystem when its drive takes no
writes (ssh_read_only_filesystem), ServerUnreachable when no connection came
about, and a write error for everything the server or the library gives no known reason for.
A WebDAV or cloud store throws with its reason (webdav-errors): "not there" only when the
server said 404 to the request itself; a missing answer never passes for a deleted file.

## ssh_read_only_filesystem

Whether the server's drive below a path takes writes, asked before an item runs
(Synchronize.md#write-protected) the way the local side is. SFTP has no code for it that
servers use: OpenSSH answers a write to a read-only file system with the plain "failure" it
has for everything unnamed. What it does offer is the statvfs extension, whose flags say
"read-only" - so that is asked, for the path or, when it is not there yet, for the nearest
part of it that is. A server without the extension, one that cannot be reached, and a WebDAV
or cloud store, which have no such question, count as writable: the write then tells.

A removal the server refused without a known reason asks the same question afterwards, so
the report names the write protection instead of nothing (removal-refusal); servers that do
send "write protect" are taken at their word. A copy and a new directory that failed ask it
as well (SyncFile.md#remote-copy-failure-reason, SyncBase.md#report_remote_dir).

## failure-reason

The transfers answer OK, error or stopped, and the directory calls answer yes or no; the
reason behind a "no" is kept beside the answer, per thread, for the caller that wants it:
ssh_take_failure_reason() hands it over and forgets it. The last reason noted wins, and a
caller that is about to ask takes whatever is left first, so that an earlier failure is not
blamed on this call. What is noted: the reason a connection did not come about
(SftpConnection.md#RemoteFailure), and after a request that failed what the session says -
gone (ConnectionLost), "permission denied", "no such file", "not supported", "write
protect". A write that failed while the drive has less room left than one request carries is
RemoteStorageFull; OpenSSH answers that with the same plain "failure" as everything else.
A failure without a known reason notes nothing, and the caller reports it as before. The
libssh2 branch for Windows notes one reason so far: a host key that is not accepted
(ServerNotTrusted), where its check is made.

## no-repeated-logins

ssh_mkdir_p() asks for the path and, when it is not there, for every level above it. When
the question failed because the server is not there or refuses the login, the levels above
would each connect again only to be told the same - and a refused login repeated that often
is what servers answer by locking the address out for a while. So such a reason
(CopyLog.md#reach) ends the walk at once.

## ssh_room_for

The bytes a file may take at a place on the server, for the check before an upload
(SyncFile.md#disk-full-on-a-server): what the statvfs extension gives as available in the
file's directory, plus the size of the file that lies there now when the upload overwrites
it in place and so gets its room back. That room is not counted when the old file stays -
the generation principle renames it aside - or when the copy goes through a part file
beside it (part-files). No answer - no extension, a drive that gives its size as zero, a
WebDAV or cloud store - means try. Tests set the answer, because a server's disk cannot be
filled for a test.

## ssh_mkdir_p

sftp_mkdir() makes one level. A copy back into a directory the source side no longer has
(SyncFile.md#parent-of-a-kept-file) may need several, so this walks up to the first existing
ancestor - never past the account's root - and creates the rest on the way down.

## ssh_rename

Renames or moves a file on the server, within the one account both paths name, for a file the
other side renamed (SyncFile.md#renames). The new path's directory has to exist; the caller
creates it (ssh_mkdir_p). SFTP's rename refuses an existing destination on most servers, and
a rename is only attempted where the comparison found none, so that is never relied upon.

## pipelined-requests

One SFTP request per 64 KiB block, each waiting for its answer, made a copy over WLAN crawl at
about 1 MiB/s against a phone whose round trip is 20-50 ms (ANDROID-CONCEPT.md section 13).
libssh 0.11's sftp_aio_* calls let several requests travel at once: ReadPipeline keeps
REQUESTS_IN_FLIGHT reads outstanding and hands the blocks back in order, WritePipeline sends
blocks ahead and collects the answers, at the end or when the window is full. Sixteen requests
of 64 KiB are a megabyte in flight, enough for a home network and small enough for the
server's window. A write request may be shortened by the server's limit; the remainder goes as
a request of its own, with its data kept alive until its answer arrives. Order is preserved on
both sides, so a stop between two blocks leaves the file as a sequential copy would have. The
libssh2 branch (Windows) still sends one request at a time.

## part-files

A copy to a phone (an account with a pinned host key, Config.md#device-accounts) is written
under the final name plus PART_SUFFIX and renamed when it is complete, with time and
permissions already set. A pass that is interrupted - the phone leaves the Wi-Fi, the battery
saver stops the app - then leaves the old file untouched instead of a truncated one that the
gallery or music app would show as broken; the part file is removed on error or stop, and a
part file that survived a crash is excluded from every listing (SyncItem.md#is_excluded). The
rename falls back to unlink and rename, because SFTP version 3 refuses to rename onto an
existing file; between the two calls the file is briefly missing, never half written. Other
SSH targets keep writing in place, as before (remote-target-stays-writable), so that a server's
ownership, hard links and ACLs on existing files are not replaced by a new file. The libssh2
branch (Windows) writes in place for phones as well.

## entry-names

ssh_list_dir() is the only way a remote name reaches SyncTree, which appends it to the local
and the remote directory path. A name FilesystemUtil.md#plain_entry_name rejects is left out
of the listing with an error in the log, so a lying server can neither write outside the target
tree nor, in a two-way item, make the source tree lose a directory it never had.

## wide-file-names

The local file is opened through std::filesystem::path, which keeps the wide name on Windows.
A narrow UTF-8 name would be read there in the ANSI code page, and a file with an umlaut in its
name would arrive under a garbled one - see Logging.md#wide-file-names.

## webdav-dispatch

The remote functions (ssh_exists, ssh_list_dir, the three copy functions and so on) are what
the synchronisation calls for any path of the form `<account>:/path`. They used to be the SFTP
implementation itself; that now lives in the namespace `sftp_backend`, once per platform as
before, and the public functions look at the account: one with an address goes to the WebDAV
client (WebDav.md#webdav), every other to SFTP. This is the single place where the two
protocols part, which is why the synchronisation, the comparison and the father-son principle
work over WebDAV without knowing it. The names still say "ssh" for that reason.

## webdav-errors

The WebDAV client throws; the remote functions answer with false or CopyResult::Error like
their SFTP counterparts. An unreachable server is logged as a warning, everything else as an
error (SyncFileSsh.md#unreachable-is-a-warning). The reason the exception carries
(HttpClient.md#reason_of) is the refusal and is noted for the caller (failure-reason), so a
store that is full, says "later" or refuses the login is reported as that and with what
follows from it (CopyLog.md#reach).

## token-renewed-once

A request a token store refused as unauthorized is made once more with a fresh token
(GoogleAuth.md#expired). A second refusal is an expired sign-in. A WebDAV or S3 account has
no token to renew, so its refused login is not repeated - a second wrong password is what
servers lock addresses out for.

## webdav-through-a-local-file

A copy between two remote sides of which at least one is WebDAV goes through a file in the temp
directory: download, then upload. SFTP to SFTP streams directly, but there is no common stream
between the two libraries, and a server-side copy would only cover the case of one account on
both sides. The file is removed when the copy ends, however it ends.

## links

What SyncLink needs of a server (SyncLink.md#places). ssh_link_info() asks for the entry itself
(lstat) and, for a link, its text and whether it leads to a directory; an entry that is not
there is an answer, a question that failed is none, and the caller must not take the one for
the other. ssh_create_link() creates a link with a text. A server that answers "not supported"
does not let links be created there, and that is LinksNotSupported, which the caller reports
once per pass instead of once per link; "permission denied" can mean the same or not
(links-refused). OpenSSH takes the two arguments of the request in
the reverse order of the protocol; libssh knows that, and SyncLink reads every link back
before it uses it. A cloud account has no links: ssh_keeps_links() says so, and the two calls
answer accordingly.

## links-refused

OpenSSH passes on the "operation not permitted" of a FAT drive as "permission denied" - the
same words it has for a directory the user may not write to. The two must not be mixed up:
the first is a warning once per pass, the second an error that would otherwise never be
told when the pass has nothing but links to carry there. So after "permission denied" the
place is tried with an ordinary file, created under the name the link was to get - which is
free, since it is the link's own preparation name (SyncLink.md#create) - and removed at
once. A directory that takes the file has no links; one that refuses it too lacks the right,
and that is PermissionDenied. Any other failure asks whether the drive is read-only
(ssh_read_only_filesystem). The probe costs two requests per refused link.

## links-windows

The libssh2 branch does what the libssh one does, links-refused included, with one difference: libssh2 does not know
that OpenSSH takes the two arguments of the request in the reverse order. So the link is
created with the text first, as OpenSSH wants it, and read back. If no link with that text
lies at the place, a server that kept to the protocol has created a link named like the text
that points to the place; when such a stray link is found it is removed, and the request is
made once more the other way round and read back again. Anything else is a failure, and
SyncLink then leaves the old target alone. This branch was written without a Windows build:
it has never been compiled or run, against any server.

## real-path

Where a path really lies on the server, with every link in it resolved, or nothing when the
path is not there or the server does not say. A server resolves a missing path lexically
instead of refusing, so the path is asked for first. The walk that follows links needs it once
for the root and once per directory link (SyncTree.md#followed-links); SshLink::resolves
tells a link that leads somewhere from a dead one without that call.

## transfer-limit

Every SFTP loop reports its progress through report_transferred(), which also paces the
transfer (TransferLimit.md#pace). One place for both, so no loop can report without being
limited.

## target-kept

Whether the target on the server is still what it was before the last copy on this thread,
whatever became of the copy. SyncFile clears away the half file of a failed or stopped copy
(SyncFile.md#restore_backup), and it may only do so when the copy did write into the target.
That is so from the moment an upload has opened the target in place, which empties it. It is
not so before that - the source could not be read, the server was not reached, the target
could not be opened - nor for a copy through a part file (#part-files), nor for a cloud store
that shows an upload only when it is complete (CloudStore.md#replaces_whole): there the
target is the old, complete file, and clearing it away deleted what was never touched. That
happened: for phones since they got part files, for a target the server would not open while
its folder let the file be removed, and for a stopped upload to S3, Google Drive, OneDrive or
Dropbox. Kept per thread, like the reason of a failure (#failure-reason); every copy starts
with "kept". The libssh2 branch for Windows says "not kept" from the start of an upload, as
it always did.

## helper-stop

A helper runs on a thread of the pool that carries no item, so it has no stop scope of its
own (Synchronize.md#StopScope) and would take every transfer for stopped. It is therefore
handed the token of the thread that owns the transfer: opening its stream and moving each
segment happen inside a scope with that token, and the question whether another segment is
to be claimed is answered from the same token. An abandoned item ends the claiming through
the owner alone, whose thread has the report.

## segments

A large file is moved in segments when it pays (ParallelSync.md#segment_policy) and the item
runs on a worker that can call helpers (Synchronize.md#stream-helpers). The owner - the thread
of the item - and each helper have a stream of their own: their own connection, their own
handle on the remote file and their own handle on the local one, all positioned at the start
of the segment they move (SegmentedTransfer.md#SegmentedTransfer). Within a segment the
requests are pipelined as for a whole file (#pipelined-requests); the read pipeline gets the
length of the segment and asks for no byte beyond it. Every stream pays the transfer limit
for its own bytes (TransferLimit.md#spend), so the sum stays within the limit; the progress
is reported by the owner alone, with the bytes of all streams, since only its thread belongs
to the item. Over SFTP uploads, downloads and copies from server to server (#relay) go in
segments, from a cloud store downloads (#cloud-segments) and to S3 uploads (#cloud-parts).
What decides and runs the segments stands in front of the two SFTP branches and is the same
for all ways. The two counters are for the tests: how many files
went in segments and how many segments helpers moved.

## short-read

A request of a segment that returns fewer bytes than were asked for fails the segment. The
blocks are written one after the other, so a short block in the middle would shift
everything behind it; the segments are cut within the size the server reported, so a short
block means the file changed.

## helper-stream

What a helper holds for its segments: the log context of the item it helps
(Logging.md#LogContext-handed-on), a connection of its own, and the two file handles. It is
built on the helper's thread and ends there. A helper whose connection or file cannot be
opened hands back no stream and the transfer goes on without it. The reason of a segment that
fails on a helper reaches the item through the faults the streams of a file share
(#stream-faults).

## segmented-upload

Written where a whole file would be written: in place on ordinary servers, so that ownership,
ACLs and hard links of an existing target stay (#part-files), and under the part name for a
phone. The owner opens the file as for any upload, which empties it; helpers open it without
truncating and write at the positions of their segments. While the upload runs the file
under the final name has holes, as it is short while a whole file is being written. When all
segments are through the size on the server is compared with the source, then time and
permissions are set. A failed or stopped upload in place leaves a half file, which SyncFile
clears away as after any upload (SyncFile.md#restore_backup); the old content is gone then, as
it is with a file that goes in one piece. An earlier version wrote every upload in segments
through a part file; that kept the old content after a stop but replaced the target by a new
file, and writing in place was chosen for these servers.

## segmented-download

Written to the final name plus PART_SUFFIX, made as large as the file at once so that every
stream can write at its position, and renamed when all segments are through; otherwise the
part file is removed. PartFile does that for downloads over SFTP and from a cloud store
alike: whatever way the function is left, a part file that was not published is gone.
SyncFile has moved an existing target aside before the copy and puts it back when the copy
fails.

## relay

A copy from server to server in segments. A stream holds a connection to either server, a
handle on the source file and one on the target file; a segment is read from the one and
written to the other at the same position, both pipelined, without touching the local disk.
The target is written where a whole file would be written, in place or for a phone under the
part name, and its size is compared with the source at the end (#segmented-upload). A segment
that fails does not tell the transfer why; so that the message names the right side, the
faults the streams share (#stream-faults) carry a mark that is set when the source gave less
than was asked for.

## relay-accounts

A helper between two servers opens a connection on either account, so it is called only
while both accounts bear a further one: the count is the smaller of the two
(Synchronize.md#stream-helpers). With both sides on the same account that account is asked
once, as the item itself counts once on it (ParallelSync.md#admits).

## stream-faults

What the streams of one file tell each other and the item: whether the source gave too little
(#relay), and the reason the session of a helper names for a segment that failed. Reasons are
kept per thread (#failure-reason), so a helper's reason would be lost with its thread; it is
put here instead and the item's thread notes it when the transfer is over. The reason of the
item's own connection is noted after it and wins when there is one.

## cloud-segments

A download from a cloud store in segments: each stream asks for its segment with a Range
header (HttpClient.md#ranges) and writes it into the part file (#segmented-download) through a
handle of its own. It is tried when the item runs on a worker with helpers, the store reads
ranges (CloudStore.md#ranges) and the size the store reports is large enough
(ParallelSync.md#segment_policy); the size costs one question more per file, asked only when
helpers are to be had at all. The time of the file is the one the store reported. A helper
needs no connection of its own to open: each thread has its HTTP handle
(HttpClient.md#connection-reuse).

## range-ignored

A server that answers a range with the whole file is noticed before a byte is written
(HttpClient.md#ranges). The owner's first segment finds that out, the segments end, and the
file is fetched in one piece as before - no failure, only the time of one request lost.

## cloud-parts

An upload to S3 in parts (S3.md#parts): the segments are the parts, numbered by their
position, and each stream sends its parts from a handle of its own on the local file. The
tags are collected in a list with one place per part, which each stream fills for its own
parts only, and the upload is completed when all are through. Otherwise - a part failed, the
user stopped - it is abandoned. The parts have the size of the policy, enlarged for a file
that would otherwise need more parts than S3 takes. Until the upload is completed the bucket
shows the old file or none, so there is no half file to clear away.

## cloud-mishap

The cloud calls throw, and an exception must not leave a helper's task
(Synchronize.md#worker-exceptions). Each segment therefore runs guarded: the first exception
of any stream is kept, the segment answers false, and when the transfer is over the item's
thread throws it again, into the handling every cloud call has (#webdav-errors) - with the
reason, the renewal of an expired token and the message as for a file in one piece. A range
that was ignored is kept apart, since it is no failure (#range-ignored).

## segments-windows

The libssh2 branch moves segments as well. A segment is read or written block by block at
its position; libssh2 answers each request before the next, so there is no pipeline to give a
length to, and a read that returns less than was asked for is simply continued. The three
copy functions keep their shape: where they would start their loop they ask whether the file
goes in segments and, if so, run the segments instead of the loop, on the handles they have
opened. Uploads and copies between servers write in place as the loop does; a download goes
through the part file, which takes the name of the empty file the function had created. A
helper's reason is not handed on here, the branch notes none for transfers
(#failure-reason). This code is not covered by the tests of this repository, which need the
libssh build; its segment functions were checked once against a server with a small program.

## helper-session-windows

What a helper needs of a connection in the libssh2 branch, which has no connection class:
socket, session, SFTP channel and one open file, set up in the order the copy functions use
and released in reverse when the stream ends. Any step that fails leaves the helper without a
stream and the transfer goes on without it.

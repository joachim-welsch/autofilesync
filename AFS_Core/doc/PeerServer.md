# PeerServer

Module comment for the module `afs_core.peer_server` (PeerServer.cppm / PeerServer.cpp).

## peer_server

The serving end of the file protocol between two paired computers: it answers the requests of
the other computer with this computer's files, with the rights of the user the program runs
as. DeviceLink decides who may ask (DeviceLink.md#files); this module only answers.

## greeting

The first line of a file session. It carries the user's home directory in the form of a
remote path (see paths), so the folder dialog on the other computer can start there
(PeerClient.md#home) instead of at the root of a file system the user has never looked at.

## serve

Reads one request line at a time and answers it, until the connection ends, `wanted` says no
or nothing was asked for IDLE_LIMIT. `wanted` is asked while waiting and again once a request
has arrived: a request may have waited in the buffer while the computer was being unpaired,
and it must not be answered then. The idle limit frees a connection the other side forgot;
the client simply opens a new one (PeerClient.md#retry).

## requests

One JSON object per line with an `op`: stat, list, mkdir, remove, move, get, put. The answer
is a line with `ok` true and the result, or `ok` false with a reason and a message
(PeerProtocol.md#reasons). After a refusal the session goes on - the next request is answered
as if nothing had happened.

## paths

A remote path is absolute, with forward slashes, in UTF-8. On Unix it is the path itself. On
Windows the drive is the first part - "/C:/Users/anna" - and "/" lists the drives, so that the
folder dialog can climb from one drive to another. A path that is not absolute or contains ".."
is refused as an invalid name: no request needs one, and a path that climbs is either a
mistake or an attempt.

## links

A symbolic link to a file is listed as that file. A link to a directory is left out, like a
link that leads nowhere and anything that is neither file nor directory: the engine treats this
side like a cloud drive without links (SyncFileSsh.md#links), so nothing would stop a link
that leads back into its own tree from being followed in a circle.

## list

The whole listing is collected before the first line is sent - the count and then one line per
entry. An error halfway through the directory thus becomes a refusal, never a listing that
ends early and looks complete: a short listing of a source would delete in the target.

## remove

Removes a file or an empty directory. A directory with content is refused; the engine empties
it first, as it does over SFTP. Something that is already gone counts as removed.

## move

Refuses when the target exists. A move that replaced a file would lose it without the
generations or the recycle bin having seen it.

## get

Answers with size and time and then sends the content in frames (PeerChannel.md#frames). The
size is what the file had when it was opened; the frames say how much there really was.

## put

The content goes into a file with PART_SUFFIX next to the target and is renamed over it only
when the last block has arrived, the file is closed and its time is set - so the target is at
every moment either the old file or the complete new one, and a leftover is never taken for a
file (SyncItem.md#is_excluded). Before anything is opened the announced size is compared with
the free space, so a full drive is reported before the transfer and not after it. When a write
fails the remaining frames are still read and dropped: the stream must be read to its end for
the connection to stay usable, and the refusal goes out in place of the confirmation. A time
that cannot be set is a refusal too - a copy with the wrong time would be copied again on
every pass.

## refusals

Every failure inside a request is thrown as a Refusal with the reason the file system gave
(FilesystemUtil.md#reason_for_failure) and turned into the answer in one place.

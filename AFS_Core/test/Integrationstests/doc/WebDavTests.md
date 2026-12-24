# WebDavTests

Module comment for WebDavTests.cpp.

## WebDavTest

Each test starts a WebDAV server of its own (WebDavTestServer.md#WebDavTestServer) on a
directory below the temp directory, so "the server's files" can be prepared and inspected
through the file system. The account that points at it is added to the configuration, because
the remote functions and the synchronisation look accounts up by name. TearDown resets the
configuration, stops the server and removes the directory. Without python3 the tests are
skipped.

## PlainWebDavTest

The same with a server that ignores X-OC-Mtime and stamps uploads with the upload time, like
servers other than Nextcloud and ownCloud (WebDav.md#modification-time). The tests show what
still has to hold there: nothing is uploaded twice, a changed file goes up, and a two-way item
does not take the upload time for a change made on the server.

## difficult-names

A blank, umlauts and a percent sign: each has to survive the percent-encoding on the way to the
server and the decoding of the listing.

## WrongPasswordIsAnErrorNotAnAbsence

A refused login must not look like "the file is not there" (WebDav.md#errors).

## UnencryptedAddressOutsideThisComputerIsRefused

Needs no network: the address is refused before any connection is made. The second address
begins with "http://localhost" without being this computer (WebDav.md#https-only).

## two-way

Changes and deletions in both directions through a sync state, with the delete mode set to
permanent for the second half so the local deletion does not depend on a recycle bin.

## NextcloudLayoutTest

A server laid out like a Nextcloud: the files are below `/remote.php/dav/files/anna`, and every
other address, the front page included, answers 405. The tests enter what a user enters, the
address of the server, and expect the address of the files.

## limit-in-sum

The transfer limit is one for the whole process (TransferLimit.md#spend), for HTTP as for
SSH: two threads that each move 30 kB at 100 kB/s need 0.6 s together, not 0.3 s each beside
the other. The pause before the start lets the time earlier tests paid for run out. The bound
leaves a tenth of a second for the last block, which is on its way before it is paid for. The
two threads open a stop scope with the token of the test thread (Synchronize.md#StopScope);
without one their transfers would count as stopped.

## limit-stop

A transfer that is held back must still end with a stop request: the wait is taken in slices
and the next progress call of curl aborts (HttpClient.md#stop).

A download ends the same way and says Stopped, which is no error.

## ranges

One part of a file is read into the middle of a local file and the bytes around it stay
(HttpClient.md#ranges). From a server that sends the whole file instead nothing is written,
and the call says so with RangeIgnored.

## WholeFilesWebDavTest

The WebDAV server started so that it ignores Range (WebDavTestServer.md#ranges).

## directory-dialog

The dialog that lets the user pick a remote folder asks SshDirInspector whatever the kind of
account (SshDirInspector.md#webdav). For a WebDAV account it lists one level with folder,
file, size and time, starts at "/" and - asked for the whole tree - still lists one level
only. A folder that is not there gives the reason instead of an empty list that would look
like an empty folder.

## local-file

A download into a directory that does not exist and an upload of a file that is gone fail on
this computer. The upload must fail before the request is sent: a PUT without a body would
replace the file on the server with an empty one.

## server-to-server

Source and target both lie on a server. WebDAV has no way to hand a file from one account to
another, so the copy passes through a temporary file on this computer
(SyncFileSsh.md#webdav-through-a-local-file). The copy must carry content and time like a
direct one - or the next pass would copy everything again - and the temporary file must be
gone afterwards: left behind, a large backup would fill the temporary directory.

## deletion-confirmed

A two-way item for a single file is settled, then the address of the account leads nowhere.
The store answers "not there" for the file, which must not be taken for a deletion: the
local file stays and the pass reports an error (SyncFile.md#deletion-confirmed). With the
right address again nothing has changed, and a deletion that really happened on the server
still comes back.

## nonsense

The test server is told what to answer next (WebDavTestServer.md#told). A 207 whose body
is no XML - a proxy's page, a truncated answer - is an error and not an empty folder, which
a pass with deletion would take for "everything is gone". An entry without an address is
skipped.

## redirect-and-short-part

Servers answer the address of a folder without its final slash with a redirect; the
question is then asked again as a folder (WebDav.md#stat). A part of a file that arrives
shorter than asked for is an error (HttpClient.md#rewind): the rest of the place in the
target would keep what stood there before and pass for downloaded.

# OneDriveTests

Module comment for OneDriveTests.cpp.

## OneDriveTest

The counterpart of GoogleDriveTests for OneDrive: each test starts a stand-in for Microsoft's
servers (WebDavTestServer.md#OneDriveTestServer) and points the sign-in settings and the
account at it; TearDown puts the real settings back. The files live in the server's memory and
are prepared and inspected through its test addresses. Without python3 the tests are skipped.

## account-per-test

The account's name contains the test's name, because access tokens are cached per account for
the life of the process and each test has a new server.

## on_server

Every file and folder in the drive, by path.

## PagedOneDriveTest

A server that hands out two entries per page.

## login

The whole sign-in without a person (GoogleDriveTests.md#login). The server issues a new refresh
token for every login, so the test proves the token by opening the drive with it.

## difficult-names

An apostrophe, an ampersand, umlauts and a percent sign. Quotation marks and backslashes are
left out here: OneDrive does not allow them in names.

A folder is created through JSON, where a quotation mark and a control character need an
escape of their own; the test server takes the name as sent, so the test sees whether it
arrives unchanged.

## LargeFileIsUploadedInPieces

Eleven mebibytes, one more than a piece, so the upload needs two requests. The server refuses a
piece that does not continue where the last one ended.

## RenewedRefreshTokenIsKeptInTheConfiguration

After the first request the account in the configuration must hold the refresh token the
server issued with the access token, not the one it was set up with (GoogleAuth.md#renewed-refresh-token).

## ranges

One part of a file is read into the middle of a local file and the bytes around it stay
(HttpClient.md#ranges).

## local-file

A download into a directory that does not exist, an upload of a file that is gone and a
download of a file OneDrive does not have are errors. None of them leaves a file on this
computer - an empty file under the name of a missing one would be taken for the file at the
next pass - and the file on the drive stays as it was.

## address

The address of an account can be edited. One without encryption is refused before the token
leaves the computer.

## deletion-confirmed

A two-way item for a single file is settled, then the address of the account leads nowhere.
The store answers "not there" for the file, which must not be taken for a deletion: the
local file stays and the pass reports an error (SyncFile.md#deletion-confirmed). With the
right address again nothing has changed, and a deletion that really happened on the server
still comes back.

## nonsense

The test server is told what to answer next (WebDavTestServer.md#told). An answer that is
no JSON is an error, not an absent file. Addresses the drive names for the next page, a
download or an upload are followed only with encryption, and an item without a download
address is not fetched: the token and the file must not travel to a place the answer made
up.

## stopped

The transfer limit makes 200 kB last twenty seconds, and the pass is stopped after less
than half a second. Upload and download both end at once and say Stopped, which is no
error: the user asked for it. The half-sent file does not appear in the store.

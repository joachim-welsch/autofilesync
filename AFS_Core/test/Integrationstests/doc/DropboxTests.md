# DropboxTests

Module comment for DropboxTests.cpp.

## DropboxTest

The counterpart of OneDriveTests for Dropbox: each test starts a stand-in for Dropbox's servers
(WebDavTestServer.md#DropboxTestServer) and points the sign-in settings and the account at it;
TearDown puts the real settings back. Without python3 the tests are skipped.

## account-per-test

The account's name contains the test's name, because access tokens are cached per account for
the life of the process and each test has a new server.

## on_server

Every file and folder in the drive, by path, in the case the names were given.

## PagedDropboxTest

A server that hands out two entries per page.

## login

The whole sign-in without a person (GoogleDriveTests.md#login), through one of the three
registered ports (GoogleAuth.md#redirect-ports).

## difficult-names

An apostrophe, an ampersand, umlauts and a percent sign. The umlauts matter most here: they
travel in an HTTP header for the content calls, and the server refuses a header that is not
plain ASCII (Dropbox.md#header-safe-json).

## LargeFileIsUploadedInPieces

Seventeen mebibytes: a first piece, a middle piece and a last one, so all three calls of an
upload session are used. The server refuses a piece that does not continue where the last one
ended.

## PathsIgnoreCaseButNamesKeepIt

A file laid down as "Urlaub/Strand.JPG" is found under "/urlaub/strand.jpg" and reports its
name in the original case.

## ranges

One part of a file is read into the middle of a local file and the bytes around it stay
(HttpClient.md#ranges).

## local-file

A download into a directory that does not exist, an upload of a file that is gone and a
download of a file Dropbox does not have are errors. None of them leaves a file on this
computer - an empty file under the name of a missing one would be taken for the file at the
next pass - and the file on the drive stays as it was.

## address

The address of an account can be edited. One without encryption is refused before the token
leaves the computer, and one where no drive answers is an error: an absence would make the
next pass upload everything again or, in a two-way item, delete it locally.

## nonsense

The test server is told what to answer next (WebDavTestServer.md#told): something that is
no JSON, as a proxy or a captive portal in between would send. That is an error and not an
absent file.

## refused-piece

A large file goes up in pieces. The server refuses the first one
(WebDavTestServer.md#told); the upload ends with an error that carries the answer, and no
file appears in the drive.

## stopped

The transfer limit makes 200 kB last twenty seconds, and the pass is stopped after less
than half a second. Upload and download both end at once and say Stopped, which is no
error: the user asked for it. The half-sent file does not appear in the store.

A large file goes up in pieces; a stop while the first one is under way ends the whole
upload as Stopped as well.

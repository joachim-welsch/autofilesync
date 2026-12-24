# GoogleDriveTests

Module comment for GoogleDriveTests.cpp.

## GoogleDriveTest

Each test starts a stand-in for Google's servers (WebDavTestServer.md#GoogleDriveTestServer)
and points the sign-in settings and the account at it; TearDown puts the real settings back.
The files of the drive live in the server's memory, so the tests prepare and inspect them
through the server's test addresses, not through the client under test. Without python3 the
tests are skipped.

## account-per-test

The account's name contains the test's name. Access tokens and folder identifiers are cached
per account for the life of the process, and each test has a new server that knows neither.

## on_server

Every file and folder in the drive that is not in the trash, by path.

## PagedGoogleDriveTest

A server that hands out two entries per page, whatever page size is asked for.

## login

The whole sign-in without a person: a thread plays the browser, visits the consent address and
follows the redirect to the port the login listens on, while the test polls the login the way
the dialog's timer does.

## reason

The stand-in refuses a wrong token the way Google does, with the reason in `error.message`;
the exception has to carry it (HttpClient.md#reason).

## difficult-names

An apostrophe and a backslash, which the query syntax escapes, a quotation mark, which JSON
escapes, umlauts and a percent sign, which the address encodes.

A folder name with quotation marks and a control character goes through the JSON of the
request that creates it and has to arrive unchanged.

## trash

The removed file is gone for the client and for the listing of the drive, and a second removal
fails because there is nothing to remove.

## StatusAndAnswerGiveTheReason

The table of HttpClient.md#reason_of by itself, with the answers the three services give for
a full store, and a conflict that must not be taken for one. A 413 is a file that is too
large unless the answer says the store is full.

## ACertificateThatIsNotAcceptedIsAServerThatIsNotTrusted

The codes libcurl gives for a certificate it does not accept, as numbers, next to the ones
for a server that was not reached at all (HttpClient.md#errors). A server with such a
certificate is not set up for the tests.

## AStaleAccessTokenIsRenewedOnceAndTheRequestRepeated

A token the test server never issued is put into the cache. The server refuses the request
with 401; the remote layer forgets the token, fetches a new one with the refresh token and
asks again, and the caller sees none of it (SyncFileSsh.md#token-renewed-once).

## ARefusedRenewalIsAnExpiredSignInAndEndsTheItem

An account whose refresh token the server does not know: the renewal is refused with
"invalid_grant". Listing through that account is one error that names the expired sign-in
and abandons the pass, and a removal answers AccessTokenExpired (GoogleAuth.md#expired).

## ranges

One part of a file is read into the middle of a local file and the bytes around it stay
(HttpClient.md#ranges).

## local-file

A download into a directory that does not exist, an upload of a file that is gone and a
download of a file Google Drive does not have are errors. None of them leaves a file on this
computer - an empty file under the name of a missing one would be taken for the file at the
next pass - and the file on the drive stays as it was.

## token-address

The refresh token is sent to the token address. An address that is neither HTTPS nor this
computer is not asked - the name used here is never resolved - and an address that answers
something else than JSON is an error, not an empty token. Neither failure is kept: with the
right address back, the same account signs in.

## nonsense

An address without encryption is not asked. The test server is then told what to answer
next (WebDavTestServer.md#told): something that is no JSON is an error and not an absent
file, and a started upload that names no place to send the content to sends nothing.

## missing

Listing a folder that is not there and moving a file that is not there are errors with the
path in them. An empty list would read as "everything was deleted" to a pass with deletion.

A token answer with status 200 that is no JSON - the login page of a hotspot - is an error
as well, and the next request signs in anew (see #token-address).

## stopped

The transfer limit makes 200 kB last twenty seconds, and the pass is stopped after less
than half a second. Upload and download both end at once and say Stopped, which is no
error: the user asked for it. The half-sent file does not appear in the store.

# S3Tests

Module comment for S3Tests.cpp.

## S3Test

Each test starts a stand-in for an S3 service (WebDavTestServer.md#S3TestServer) with two
empty buckets and adds an account for it to the configuration. Objects are prepared and
inspected through the server's test addresses, which need no signature. Without python3 the
tests are skipped.

## on_server

Every object in every bucket, as "bucket/key".

## PagedS3Test

A server that returns two entries per page.

## signature

Every request of every test here is only answered when its signature is right, so all of them
test the signing. This test says how strong that is: when botocore is installed, the server
also computes each signature with botocore, which shares no code with the program or with the
server, and the test passes; without botocore it is reported as skipped.

## refused

A wrong secret key, a wrong region and an unknown access key each have to be an error, also
for the question whether a file exists.

## folders

A folder exists through the keys below it or through a marker of its own. A name that is only
the beginning of a folder's name is not that folder.

## difficult-names

A blank, an apostrophe, umlauts, an ampersand, a percent sign, brackets, a plus and an equals
sign: each is encoded in the address, and the encoding is part of what is signed, so a wrong
encoding shows as a refused signature.

## time

The modification time travels as metadata (S3.md#modification-time); the server reports an
upload time far in the future, so a test that read the wrong time would fail.

## LargeFileIsUploadedInParts

Thirty-three mebibytes: three parts. The server refuses to complete an upload whose list of
parts does not match what it received.

## move

The moved file must arrive with its content and its modification time, the old key must be
gone, and a taken name must stay untouched.

## ranges

One part of an object is read into the middle of a local file and the bytes around it stay
(HttpClient.md#ranges).

## parts

The steps of a multipart upload one by one (S3.md#parts): parts sent in another order than
their numbers make the file, which shows only after the upload was completed; an upload that
was abandoned cannot be completed and leaves nothing.

## local-file

A download into a directory that does not exist and an upload of a file that is gone fail on
this computer, and the object in the bucket stays as it was: an upload must not start with
nothing to send.

## plain-address

The secret key signs every request; over plain HTTP to another machine the requests, and
with them the file names and contents, would travel in the clear. An address that is neither
HTTPS nor this computer is refused before anything is sent - the name
used here does not exist and is never resolved.

## deletion-confirmed

Two two-way items for single files are settled. A file deleted in the bucket is deleted
here as well. Then the whole bucket is gone, which must not be taken for a deletion of
every file in it: the local file stays. S3 names the missing bucket, so the pass already
stops at the comparison; the test holds that outcome beside the stores that need the check
of SyncFile.md#deletion-confirmed.

## nonsense

The test server is told what to answer next (WebDavTestServer.md#told). A list that is no
XML is an error, not an empty folder. S3 answers a copy with 200 and puts a failure into
the body; the move reads it and leaves the source where it is. A file that is not there and
a folder cannot be moved. A large upload for which the server names no upload number is
not sent in parts into nowhere.

## abandoned

A large upload goes up in parts (S3.md#multipart). The server refuses the first part
(WebDavTestServer.md#told): the upload ends with an error and is called off at the server,
since parts of an upload nobody completes stay stored and are charged for. Then the
completion fails the way S3 reports it, inside an answer that says OK; that is an error as
well, and no file appears.

## stopped

The transfer limit makes 200 kB last twenty seconds, and the pass is stopped after less
than half a second. Upload and download both end at once and say Stopped, which is no
error: the user asked for it. The half-sent file does not appear in the store.

A large file goes up in parts; a stop while the first one is under way ends the upload as
Stopped, and the upload is called off at the server (see #abandoned).

# SegmentedCloudTests

Module comment for the tests of transfers in segments to and from cloud stores
(SegmentedCloudTests.cpp).

## SegmentedCloudTest

Synchronises between a local folder and a test server (WebDavTestServer.md), with two workers
so that an item can call a helper, the small policy and the slowed line of the SFTP tests
(SegmentedSshTests.md#small-segments, SegmentedSshTests.md#slowed-down). The fixtures for
WebDAV and S3 add their server and account. Configuration, policy and folders are put back.

## lettered

Like SegmentedSshTests.md#patterned, but letters only: the S3 test server hands the stored
files back as text.

## intact

A file of sixteen segments and a rest arrives byte for byte, at least one segment came
through a helper, and no part file is left. WebDAV also keeps the time.

## one-piece

A small file is fetched in one piece, and so is every upload to WebDAV, whose PUT is one
stream (CloudStore.md#parts).

## stop

A stop in the middle of a download over an existing local file: the part file is gone and the
old file is back.

## range-ignored

The server is started so that it ignores Range and sends the whole file. The file still
arrives, in one piece, and no helper was called (SyncFileSsh.md#range-ignored).

## parts

An upload to S3 of sixteen parts and a rest: the bucket holds the file byte for byte, a helper
sent at least one part, and no upload is left open.

## open-uploads

The test server counts the multipart uploads that were neither completed nor abandoned. After
a stop in the middle there is none, and the file does not show in the bucket.

## old-object

The bucket holds an earlier state of the file, uploaded by a first run. A stop in the middle
of the upload of a newer, large one leaves that object as it was
(SyncFileSsh.md#target-kept); before the fix it was removed.

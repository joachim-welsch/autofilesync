# CloudStore

Module comment for the module `afs_core.cloud_store` (CloudStore.cppm / CloudStore.cpp).

## cloud_store

The remote sides that are not SSH, behind one set of functions: WebDAV, Google Drive,
OneDrive, Dropbox, S3 and a paired computer (PeerClient.md#peer). The
remote functions and the two inspectors ask handles() whether an account belongs here and then
call these functions, which pick the client from the account's kind (SshAccount.md#url_,
SshAccount.md#cloud_drive_). A further provider needs a client with the same functions and a
line in each of them.

## by_kind

Calls the one of six functions that belongs to the account's kind. Each function of this
module names its six counterparts once, here, instead of repeating the chain of questions.

## ranges

All cloud stores read a part of a file (HttpClient.md#ranges); a paired computer does not, its
channel sends whole files. download_range() answers false when the user stopped and throws
like every other call here.

## parts

Only S3 takes a file in parts that may be sent in any order and at the same time
(S3.md#parts). The upload sessions of Google Drive, OneDrive and Dropbox and a WebDAV PUT are
one continuous stream.

## replaces_whole

Whether an upload to the store shows only when it is complete. S3 replaces an object when a
PUT or a multipart upload is through, and the upload sessions of Google Drive, OneDrive and
Dropbox put the file in place with their last step; until then the store has the old file
or none. A WebDAV PUT is a stream into the file as far as the protocol says, and a paired
computer writes as it receives. The caller uses the answer to leave the old file alone after
an upload that failed or was stopped (SyncFileSsh.md#target-kept).

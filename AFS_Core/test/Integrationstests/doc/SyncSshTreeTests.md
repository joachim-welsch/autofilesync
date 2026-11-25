# SyncSshTreeTests

Module comment for SyncSshTreeTests.h / SyncSshTreeTests.cpp.

## remote-cleanup-after-each-test

Each test removes the remote target directories it filled (DirUtil.md#remove_dirs_starting_with):
a target left standing would pass as "already synchronised" for the next test. Config is emptied
before the test adds its account and after the test.

## ssh-cleanup-needed

Cleanup: remove the local test directory. DEST_TEST_DIR belongs to the SSH test account (it was
synced there over SSH) and therefore has to be deleted over SFTP; a local fs::remove_all() would
have no access to it.

## reverse-cleanup-path

Cleanup: remove the local test directory. The remote directory written over SSH was
DEST_TEST_DIR + "_reverse" (see remoteDestPath above); it belongs to the SSH test account and
therefore has to be deleted over SFTP - a local fs::remove_all() would have had neither the
access nor the right path.

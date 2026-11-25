# DirUtil

Module comment for DirUtil.h / DirUtil.cpp.

## erase_ssh_test_dir

Removes files under an "account:/remote/path" tree via SFTP. Needed wherever a test writes
through the SSH test account: that account can own files a plain fs::remove_all() (running as
the developer's own user) has no permission to touch, which would otherwise leave a previous
run's files in place and make the next run see stale state.

## remove_dirs_starting_with

Removes a directory and its siblings whose names begin with its name, through the local file
system. The SSH tests derive a target of their own per test by appending a suffix to a shared
base name ("..._many", "..._mixed"); the server is this computer, so what the SSH test user
wrote lies on the local disk. On Windows the files inherit the rights of the directory and the
user running the tests can remove them; on Unix they belong to the SSH user, the call leaves
them, and TestMain.md#entries-of-the-ssh-user removes them.

## concat_ssh_temp

A path below the temp directory of the run, for what a test hands to the SSH server. The run
has a temp directory of its own that is opened for the SSH test user
(TestMain.md#ssh-user-writes-here), so nothing has to lie in the shared /tmp, where a test
would meet the leftovers of other runs and leave its own.

## erase_ssh_test_dir_variants

Same reasoning as erase_ssh_test_dir(), but for fixtures whose tests each derive their own
destination by appending a suffix (e.g. "..._many", "..._mixed") to a shared base name: clears
every named variant in one call. Takes the explicit suffix list rather than listing the parent
directory over SFTP - that parent is the shared system temp dir, and an unrelated entry there
with an unconvertible name would make the listing itself throw.

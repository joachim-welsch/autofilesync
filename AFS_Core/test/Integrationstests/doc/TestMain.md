# TestMain

Module comment for TestMain.cpp.

## private-temp-dir

An integration test has to leave the file system as it found it, and that has to
be checked, not hoped for. The check needs a directory nobody else writes to,
and the fixtures take their paths from the temp directory while the process
starts, in static initialisers - long before main(). The test program therefore
starts itself a second time: the first process creates a temp directory of its
own, points TMPDIR to it and runs the tests in a child; when the child has ended
it removes the directory and passes the exit code on. The environment variable
tells the child that it is the one that runs the tests. A debugger that should
see the tests directly sets the variable, and TMPDIR, itself. Windows does the
same with TMP and TEMP and starts the child with the command line it was given.

## short-name

On Windows the private directory has a name of a few characters: the tests with
long names work close to the 260 characters a path may have there, and every
character of the temp directory is one less for them.

## job

The child belongs to a job that ends with the first process. Without it, stopping
the test program from outside would stop the process that only waits, and the
tests would run on.

## debugger

Under a debugger the Windows program runs the tests itself, in the temp directory
and the profile it was started with: the breakpoints are in the process the
debugger started, not in a child. Such a run is not shielded, and the leftover
check is off.

## private-home

HOME points into the private temp directory as well, so that nothing a test
derives from the home directory - configuration, key file, default log, recycle
bin - touches the files of the user. known_hosts is copied, as the SSH tests
would otherwise meet an unknown server. The XDG variables are unset, because
they take precedence over HOME. On Windows the profile is USERPROFILE, APPDATA
and LOCALAPPDATA: the recycle bin and known_hosts come from the first, the
configuration with its key file and state from the second, the default log
from the third.

## python-of-the-user

The stand-in servers of the cloud tests are Python scripts. Python looks for the
packages a user installed below APPDATA, which now points into the private home,
so the place they really are in is handed over in PYTHONUSERBASE.

## config-of-the-user

Where the configuration of the user lies, noted in an environment variable before HOME is
replaced. The tests against the real Google Drive (GoogleDriveLiveTests.md#account-of-the-user)
read the sign-in of the user from there; nothing is ever written to it. The path is worked out
here by hand instead of asking Config, because Config would move a configuration from its old
place to the new one on the way, and a test run must not change the files of the user.

## ssh-user-writes-here

The SSH tests reach the temp directory through the local SSH server as the SSH
test user, who has to create directories in it. On Windows the directory gets an
access entry for everyone that its content inherits; what the SSH user creates
there inherits the rights of the user running the tests as well, who can
therefore remove it.

## dir-the-ssh-user-can-reach

The private temp directory is opened up for the SSH test user, but that only
helps when the user can traverse the directory it lies in. macOS gives every
user a temp directory of their own, readable by nobody else, so the private
directory goes to /tmp there; on Linux the temp directory is the shared one
already.

## LeftoverListener

Compares the names in the private temp directory before and after each test.
Names only: the scratch log grows with every test.

## GlobalStateListener

The tests share one process, and with it Config, the recycle bin, the log and
Synchronize. What a test leaves in them the next test starts with: an account of
the same name, a bin that points into a directory that is gone, a file name
Config writes to. The listener compares before and after each test what Config
holds (items, accounts, devices, its file name, the encryption recipient), where
the recycle bin and the log are, whether a Synchronize instance is alive and
which directory is the working directory, and reports a difference like a file
left behind. The stop flag of Synchronize is not compared: every test that
synchronises clears it for itself.

## leaks-fail-in-the-environment

When OnTestEnd() runs, the result of the test is already final, so a failure
raised there would not count. The differences are collected and reported in
TearDown() of the environment, which does make the run fail, each with the name
of the test that caused it.

## ScratchLogEnvironment

Logging goes to a file in the temp directory from the first message on and the
file is deleted at the end. Tests that need a log of their own use ScopedLog,
which returns to this file.

## ScratchDirCleaner

Most fixtures work in the shared directories of TestPaths.h and FileUtil.h and
used to remove only their files, so each test inherited the directories of its
predecessors - and some silently relied on that. The shared directories are
removed centrally after each test; everything else a test creates it has to
remove itself, which the LeftoverListener checks.

## listener-order

googletest calls the listeners in reverse order at the end of a test: the
cleaner is appended last, so it runs before the LeftoverListener compares.

## entries-of-the-ssh-user

What an SSH test wrote on the remote side lies in the same temp directory but
belongs to the SSH test user, so only that user can remove it. Entries with a
foreign owner are removed through SFTP (SshTest.md#remove_remote_tree).

## arbiter-locks

SyncArbiter never unlinks its lock files, since removing a lock file another
process may be about to lock would let both hold it. The files of the test scope
are removed here.

## item-status

Every real pass of Synchronize writes the item's status (ItemStatus.md#directory) into the
temp directory. Removed here after each test, so that not every test that synchronises has to
know about it. The key file of the encryption tests (EncryptionKey.md#identity_file) goes the
same way.

## unknown-host-keys

Without a registered decision the Windows build refuses an SSH server whose key known_hosts
does not hold (SshHostKeyVerification.md#unknown-host-key). The tests accept such keys, which
is what every build did before the decision existed.

# TestPaths

Module comment for TestPaths.h.

## TestPaths

Test fixtures need two kinds of on-disk locations: read-only resources checked into the repo,
and a writable scratch area for sync source/target dirs. Both used to be hardcoded to one
developer's Linux home directory, which only exists on that one machine.
LIB_SOURCE_DIR (set from $HOME by CMake) and the OS temp dir make the fixtures work on any
machine and platform.

## user-config-dir

The name of the environment variable in which the test program hands the directory of the
user's real configuration to the tests (TestMain.md#config-of-the-user).

## process_id

Tests that create scratch files name them after the process id so that two test runs
on the same machine do not disturb each other. The CRT only offers `_getpid` and POSIX
only `getpid`; the single wrapper here saves every fixture its own `#ifdef`.

## native

Paths are put together with '/' and handed out with the separator of the platform, because
tests compare them as text with what the synchronisation reports.

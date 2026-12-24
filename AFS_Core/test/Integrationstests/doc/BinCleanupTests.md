# BinCleanupTests

Module comment for BinCleanupTests.cpp.

## BinCleanupTest

The clean-up of the recycle bin by age (BinCleanup.md) on a bin of its own in the temp
directory (ScopedRecycleBin.md), with the current time passed in so that no test depends on
when it runs.

## deleted

Puts a file into the bin under the name the program gives a deleted file, stamped with a
deletion that lies the given time back.

## age

Thirty days: files deleted 31 days and 30 days and an hour ago go, 29 days and today stay.

## unstamped

A file somebody put into the bin by hand has no time of deletion and stays whatever the age.

## empty-directories

The directories a removed file leaves empty go with it; the bin directory itself stays, also
when it is empty at the end.

## stamped-directory

A directory deleted as a whole carries the stamp in its own name; its files go by that age,
and the directory with them.

## BinCleanupPassTest

run_if_due() as Synchronize calls it (BinCleanup.md#run_if_due), with the period and the
delete mode in the configuration and a log of its own (ScopedLog.md#ScopedLog). The
period is put back after each test.

## pass-switched-off

Neither a period of zero nor permanent deletion removes a file that is long overdue. Both
return before the interval is looked at, so this test does not use up the one clean-up the
process has per hour.

## pass-due

The first pass of a process cleans up at once: the overdue file goes, the younger one stays
and the log says how many went. A second pass right after it leaves a newly overdue file
alone (BinCleanup.md#INTERVAL). The interval is kept per process and cannot be reset, so the
test holds once per program run - not under --gtest_repeat, and not after another test that
lets a pass clean up the bin.

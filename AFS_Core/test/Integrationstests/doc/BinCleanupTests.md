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

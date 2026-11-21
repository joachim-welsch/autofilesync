# RestoreTreeTests

Module comment for RestoreTreeTests.cpp.

## RestoreTreeTest

An encrypted target made by a real pass of a tree item and brought back by RestoreTree.md into
a third folder. A fresh key per test, as in TargetEncryptionTests.md.

## whole

Three files, one of them empty and one of several chunks two directories down, come back with
their content and time; the progress names each file, and the target is still encrypted.

## mixed

A plain file in the target comes along, the leftover of an upload does not, and the earlier
version only in a second run that asks for versions - which finds the other two files already
there.

## existing

A file the user has in the destination already is kept as it is and counted; the missing one
is restored beside it.

## failures

A file cut short and a file encrypted for another key are named as failures and leave nothing
in the destination, not even a temporary file; the intact file comes back.

## refusal

Destination inside the target, target inside the destination, a missing folder and a missing
key each refuse with their reason, and no folder is created.

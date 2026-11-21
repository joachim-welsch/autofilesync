# RecycleBinTests

Module comment for RecycleBinTests.cpp. FileDeleteTests.cpp covers the way into the bin through
delete_file(); these tests address the bin directly, including the way back.

## RecycleBinTest

Items are relative to the current working directory, so every test runs inside a working
directory of its own. Both the working directory and the path of the bin are process-wide state
and are put back afterwards, otherwise later tests would resolve their relative paths elsewhere.

## RestoreItemPutsTheFileBackWhereItCameFrom

The origin directory is removed first: a directory tree deleted as a whole has to be restorable
file by file.

## RestoreItemNeverOverwritesAnExistingFile

Between deletion and restore the user may have created a new file of the same name. Neither of
the two versions may be lost, so the restore fails and the item stays in the bin.

## items-must-stay-inside-the-bin

An absolute path or a ".." that climbs above the bin would make add_item() move a file to, and
restore_item() take a file from, an arbitrary place of the filesystem. The second add_item() of
ItemsEscapingTheBinAreRejected hides the escape behind a directory name, which only shows after
the path is normalized.

## ListItemsSurvivesANewBinPath

The items are read from the directory and not from a member list, so they are still there after
the bin was pointed elsewhere and back - the same happens at a restart of the program.

## ADanglingSymlinkCanBeBinnedAndRestored

fs::exists() follows the link and answers false for a dangling one. Such a link is still an entry
the synchronisation has to be able to delete, and restoring it must not resolve it either.

## ConcurrentAddsLoseNoItem

The synchronisation deletes from several threads at once; the threads race in creating the
mirrored directories and in moving the files.

## RecycleBinOnAnotherFilesystemTest

The bin on another filesystem than the files, which is what a user gets who puts the bin on
another drive. /dev/shm serves as that other filesystem; where it is missing, not writable or
the same device as the temp directory, the tests are skipped. Linux only.

## FileTravelsToTheBinAndBack

Without rename() the file is copied and removed (RecycleBin.md#move). Content and modification
time must survive both directions; the test found that the time did not.

## DirectoryTravelsToTheBin

A deleted directory goes to the bin as a whole. The test found that across filesystems it did
not go at all, so every directory deletion of a sync failed with such a bin.

## AddItemNeverReplacesAnItemInTheBin

The second file of the same name must stay where it is and the first must stay in the bin:
before, the rename replaced the binned file without a word.

## AddRefusalSaysWhyAnItemDidNotGoIn

A missing source and a taken name are told apart, and neither moves anything; a free name
takes the file.

## AnItemOnAReadOnlyFilesystemIsRefusedBeforeAnythingIsCopied

The test's override only changes what the drive says of itself (FilesystemUtil.md#read_only_filesystem),
so a bin that copied first would succeed here and the file would be gone: the file still
being there, and no bin directory, is the proof that nothing was tried. A missing file stays
"not there" on such a drive.

## AFileTheBinHasNoRoomForStaysAndNothingIsCopied

The bin on another file system and a drive said to have three bytes: the seven bytes of the
file do not fit, the answer is RecycleBinFull and the file stays. With seven bytes of room
the same file goes in (RecycleBin.md#no-room).

## RoomIsNotAskedForWhereTheFileIsOnlyRenamed

The bin on the file's own drive, said to be full: the file is renamed into the bin all the
same, since that takes no room.

## RemoveItemDeletesTheFileAndTheDirectoriesItLeavesEmpty

The removed file takes its two emptied directories along and leaves the one that still holds
a file. A missing item and a path out of the bin are refused, and removing the last item
leaves the bin directory itself (RecycleBin.md#remove_item).

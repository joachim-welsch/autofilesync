# SyncProgressTests

Module comment for SyncProgressTests.cpp.

## latest-file

A new file starts at zero bytes, whatever the file before had reached - otherwise the bar
would show the new file as far along as the old one for a moment.

## no-file

The comparison of two files reports its size without a name (SyncProgress.md#file). The name
of the file that was shown last stays, as it did when the dialog kept the last name itself.

## files_done

What the bar counts as done: the files of the items that have finished plus, for every item
under way, the files it had handled before its current one. Closing a lane moves the item's
files from the second kind to the first in one step, so the number does not dip in between.

## lanes

A lane is a line of the progress dialog, so the lowest free one is given out and a freed one
is used again: the lines stay where they are while items come and go. There are as many
lanes as there can be workers; an item that still finds none is not shown, and its files are
counted all the same.

## threads

Eight items report two hundred files each from their own threads while another thread reads
the whole time. No file is lost, nothing stays open, and no two readings in a row show fewer
files than before - a bar that jumps back is what the single mutex of SyncProgress is there
to prevent.

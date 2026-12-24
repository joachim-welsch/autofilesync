# GenerationsTests

Module comment for GenerationsTests.cpp.

## GenerationsTest

The limit on earlier versions (Generations.md) through real passes of a directory item with
the father-son principle. The name tests above the fixture need no file system.

## replace

Writes new content into the one source file and runs a pass, which must copy exactly that
file; each call therefore makes one more generation in the target.

## own-names

Names that look similar but are not generations of the file: another file's, one without a
number, one with letters, one too long to be a number. A generation of a generation is found
when that generation is the file asked for.

## next

The highest number plus one, also when lower numbers are missing (Generations.md#next).

## surplus

The oldest beyond the limit, in the order they are removed.

## limit

Five contents with a limit of two: the two newest earlier versions stay, and they carry the
numbers 3 and 4 - the numbering went on although 1 and 2 were removed in between.

## limit-set-later

Four versions piled up without a limit; the first replacement with a limit of one trims them
all at once.

## other-files

A generation of another file and a ".bak.x" of the user lie in the same directory and are
neither counted nor removed.

## pile

A file that is the same on both sides, so that a pass has nothing to copy, with the given
number of earlier versions beside it in the target.

## whole-target

Piles of unchanged files, one of them two directories down, are trimmed by
Generations.md#prune_target; the current files stay as they are and a second call finds
nothing.

## item-scope

What the item does not synchronise keeps its ".bak" files: a name outside the wildcard, an
excluded file, a subdirectory of a directory item, an excluded directory of a tree item.

## not-trimmed

No limit, no father-son principle, or a stop request: nothing is removed.

## file-item

A file item trims the pile of its one file, whether the target names the directory or the
file, and leaves the neighbour's.

## pass

A preview leaves the pile alone; a real pass trims it although the file itself did not change
(Synchronize.md#prune_generations).

## not-removable

The oldest generation is a directory with content, which the removal of a file refuses. It
stays untouched, and the surplus behind it is removed all the same.

## not-set-aside

The target directory takes no new names, so the current file cannot be renamed into a
generation. The pass reports that and leaves the file as it is: overwriting it without the
generation the item promises would lose the earlier version. The permissions are put back
before the assertions.

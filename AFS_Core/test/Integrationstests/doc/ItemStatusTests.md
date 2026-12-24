# ItemStatusTests

Module comment for ItemStatusTests.cpp.

## ItemStatusTest

The status of an item (ItemStatus.md) as a file, as a text and as Synchronize records it. The
test build keeps the files in the temp directory (ItemStatus.md#directory); the fixture removes
the directory, the files written with an explicit path lie in the test's own tree. Times are
passed in, so no test waits for a minute to pass.

### config-home

Removing an item from Config removes its sync state as well, which lies next to the
configuration - without a configuration directory of its own the test would delete the state
of the user's items "Fotos" and "Briefe" (ScopedConfigHome.md#ScopedConfigHome).

## run_single_pass

A Synchronize of type Single on its own thread; the item's LastRun appears when its pass is
done (Synchronize.md#record_last_run), which is what the test waits for.

## damaged

An empty file, a foreign file, one that ends after the first field and one with a time that is
no number: each is no status, and none of them throws.

## write-interval

One second before the interval the file still holds the first pass; at the interval it is
rewritten; a changed outcome does not wait (ItemStatus.md#WRITE_INTERVAL).

## other-paths

After the target was changed the old status no longer belongs to the item, and the next failed
pass must not inherit a success of the old target (ItemStatus.md#sides-must-match).

## age

The borders of the four wordings, and a pass that seems to lie in the future.

## pass

A preview synchronises nothing and leaves no status; a real pass leaves one that succeeded at
the time it ran.

## unreachable

The source directory is gone: the pass says so, and the success recorded before stays.

## leaves-with-item

Both ways of removing an item from the configuration take its status file along, and only
its own (Config.md#state-leaves-with-item).

## line-ends

An error text from a Windows peer or a server answer ends its lines with CR LF. The status
file has one field per line (ItemStatus.md#line-format), so a carriage return has to be
escaped like a line feed, or the text came back shortened on a system that reads CR as a
line end.

## not-writable

A regular file stands where the status directory should be. Writing fails without throwing
and without touching that file; the status is a convenience and must never end a pass.

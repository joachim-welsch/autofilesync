# SyncArbiter

Module comment for the module `afs_core.sync_arbiter` (SyncArbiter.cppm / SyncArbiter.cpp).

## SyncArbiter

Cross process arbitration between the GUI and the backgroundsync daemon: both run the same
Synchronize engine over the same configuration, so only one of them may synchronise at a time.
The GUI has priority - the daemon pauses between its passes for as long as a GUI synchronisation
is running.

## acquire

Blocks until this process may synchronise; calling it again while already held returns
immediately. Returns false when abort is requested first, so a stop request is never delayed by
whatever the other process is doing. The other process is polled, since nothing announces its
release; the wait between two looks ends with the stop request (StopWait.md#passed).

## yield_requested

True for the daemon while it holds its turn and the GUI has announced that it wants to
synchronise - the GUI announces itself first and then waits for the daemon (#acquire). A
daemon whose pass does not end by itself, because items are started while others are still
under way (Synchronize.md#continuous-rounds), asks this before it starts anything and so lets
its turn run out. The GUI never yields: it has priority.

## active_event_

A HANDLE to the event announcing that this side synchronises; it lives in the user's private
namespace (UserObject.md#userobject). It is deliberately kept as
a plain pointer so that no Windows header leaks into everything that synchronises.

## per-user-lock-path

The lock files live in the configuration directory (`sync-foreground.lock`,
`sync-background.lock`): daemon and GUI only need to meet when they run under the same account,
which they must anyway to share the configuration there. An earlier version kept them under a
predictable name in /tmp, where any other account could create the file first and the arbiter
would then see the other side as inactive. The directory is created on demand because the lock
may be taken before the configuration was ever saved.

## TEST_SCOPE

The test build announces itself under names of its own. With the shared names every test that
synchronises would wait for the passes of a daemon installed on the same machine, and the tests
of the arbiter itself would arbitrate against that daemon instead of against each other.
The test build also keeps its lock files in the temp directory of the process, which the test
run owns and removes, so a test never touches the user's configuration directory.

## use_private_scope

Switches a process to the TEST_SCOPE names at run time. The GUI tests need this because they link
the shipped library, which is compiled without _TEST: otherwise every synchronisation in a GUI
test waits for the passes of the user's running daemon - for example a 15 s SSH connect timeout,
longer than a test waits for a copy - and the daemon in turn pauses while a GUI test synchronises.
Must be called before the first synchronisation starts.

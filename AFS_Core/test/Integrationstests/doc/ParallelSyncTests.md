# ParallelSyncTests

Module comment for ParallelSyncTests.cpp.

## patience

How long a test waits for something that must happen. A synchronisation that works meets
every expectation within milliseconds; the limit only keeps a broken one from hanging the
test run, and the test then fails on the expectation instead.

## Meeting

Item passes arrive and wait until the expected number is present. Two passes that run one
after the other can never meet: the first waits for the second, which is not started before
the first returns. A meeting that takes place therefore proves that the passes ran at the
same time, without any assumption about how long a copy takes.

## left-as-found

Every test works below a directory of its own in the temp directory, named after the
process, and removes it. The configuration is reset by ScopedConfig, which also brings back
the settings - the switch and the number of workers - and the hook is taken away again in
TearDown, so that a later test of another file is not called by it.

## workers

The rule of ParallelSync.md#worker_count, laid down as numbers: switched off there is one
worker whatever number is stored; switched on, 0 means the automatic number, and a stored
number is kept between two and what this computer allows - a configuration copied from a
larger computer must not start sixty threads on a small one.

## overlap

Two items share a place when any root of one is the same as, or lies above or below, any
root of the other (ParallelSync.md#may_run_together). The rule does not ask which side is
read and which is written. The last case writes the same directory with a ".." in it: places
are compared after they were normalised, not as text.

## links

An item that follows links can reach any directory of the computer through one of them, and
which ones is only known while it runs. It therefore never runs with another item that has a
local side (ParallelSync.md#links).

## accounts

A path on a server is a place of that account: the same path on two servers does not touch,
two paths below each other on one server do. On top of that an account serves at most two
items at a time and a phone one (ParallelSync.md#admits). The accounts need no server here -
the rule only reads the configuration.

## IndependentItemsRunAtTheSameTime

The hook is called on the thread of the item pass before anything is copied. Both passes
meet in it (Meeting), which they only can when two workers run them at the same time.
most_running_items() is the engine's own count of the passes that were under way at once.

## switched-off

Without the switch the stored number of workers does not count: the items run one at a time
and in the order of the configuration, which is the behaviour before there were workers.

## width

Six items and two workers: with a hook that takes its time the engine has every reason to
start more, and must not.

## ItemsThatShareAPlaceRunOneAfterTheOther

The target of the first item is the source of the second. They run one after the other
although four workers are free, and in the order of the configuration - so the second one
finds what the first one brought, and the file arrives in the last directory within one
pass.

## overtaking

The second item has to wait for the first; the third has nothing to do with either. It is
started while the second one waits, which the meeting of the first and the third proves.

## AFailingItemLeavesTheOthersAlone

The counterpart of SynchronizeTests.md#OneItemFilesystemErrorDoesNotStopOtherItems with the
workers switched on: an item whose source cannot be read fails on its own worker, and the
other two copy.

## StopEndsEveryRunningItem

Two of three items are under way - they wait in the hook for the stop - when the test asks
for it. Both end, the engine reports that it has finished, and the third item is never
started: started_items() counts the passes that were handed to a worker.

## preview

The first item is held back in the hook, so the other two are finished long before it. The
plan still lists the steps item by item in the order of the configuration, because the
results are put together in that order and not in the order the workers finished
(Synchronize.md#item-outcome).

## counting

Every item counts into a number of its own and the numbers are added when the results are
put together; six files in five items come out as six.

## continuous

The loop goes on after the first pass with the workers switched on: a file that is created
after everything was copied arrives in a later pass, and the same item is run again without
trouble.

## progress

While two items are under way - they meet in the hook, see Meeting - the progress names both
of them, each in a lane of its own (SyncProgress.md#SyncProgress); afterwards no lane is
open and both files count as done. With one item at a time there is one lane, the first, and
it names the item that runs: the picture the progress dialog showed before there were
workers.

## log-context

With several items under way their log lines mix. Every line an item writes then carries its
name in front of the text (Synchronize.md#log-context): the test takes the lines that mention
an item's source or target folder and expects the name of that item in each. The log is at
Info: at Debug the coordinator writes lines about the folders as well, while it decides which
items may run together, and those belong to no item. With one
item at a time the log reads as it always did.

## host-key-questions

Workers that meet unknown host keys at the same time must not put several questions on the
screen (SshHostKeyVerification.md#HostKeyQuestions). The decisions of the tests stand in for
the message box: they count how many are open at once. To have a second thread wait for
certain, the first decision starts it and returns only when the queue reports a waiter. A
decision that throws must not leave the others waiting for ever.

## Starts

Counts in the start hook how often each item was started and lets a test wait for a count.
It also holds an item in its hook until the test releases it - the stand-in for a backup that
takes hours. The hold gives up after twice the patience, so a failing test still ends.
A continuous synchronisation goes on calling the hook until it is destroyed, which the fixture
does only after the test body has ended. The counter therefore ends the synchronisation in its
own destructor, before its mutex goes; ThreadSanitizer found the first version without that.

## stage-two

In continuous mode the coordinator does not wait for all items before the next round
(Synchronize.md#continuous-rounds): while one item is held in its hook, another one with a
pause of zero is run again and again and copies a file that appears meanwhile. The item under
way is not started a second time beside itself, and an item that shares a folder with it stays
out however many rounds pass, until the first is done.

## stage-two-stop

A stop request starts nothing more, and the synchronisation is only finished when the item
under way has ended: its outcome is collected and its line of the progress is free. One more
start of the short item is allowed for - it may have been on its way when the stop came.

## stage-two-yield

The background service has to let the program in (SyncArbiter.md#SyncArbiter). With an item
under way it cannot stop at once, but it starts nothing new while the program waits
(Synchronize.md#yield-to-the-program); the program gets its turn when the item has ended, and
the service starts again only after the program has released. A SyncArbiter of the test plays
the program. The pauses are longer than a round of the service.

## taking-turns

Two items that share a folder never run together, and both are due all the time. Whichever
stands first in the configuration must not be started again and again while the other waits:
the one that was started longer ago goes first (Synchronize.md#taking-turns).

## item-throws

An exception that escapes an item (Synchronize.md#worker-exceptions), thrown here from the
start hook. On a worker it is noted as a pass that broke off, the item counts as finished and
the other items run to their end. With one item at a time the exception ends the pass and
leaves the same note (Synchronize.md#pass-aborted); the run still finishes instead of taking
the program down.

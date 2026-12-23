# Synchronize

Module comment for the module `afs_core.synchronize` (Synchronize.cppm / Synchronize.cpp).

## role_

Defaults keep the test-only default constructor usable; the real constructor sets both from its
role argument.

## item-memory

What the engine remembers about an item from pass to pass, one entry per item name: whether
it was reachable the last time, so an item that stays unreachable is reported once instead
of once per pass (CheckPath's own lines are Info); how many files its state knows
(#sync-state); when its earlier versions were last trimmed (#prune_generations); and whether
its SSH target is a directory, asked of the server at most once a minute.

The entries are created by the thread of the pass before any item is started, and a std::map
keeps its entries where they are. While the pass runs, an entry is only touched by the one
thread that runs its item - an item never runs twice at a time (#parallel-pass) - so the
entries need no lock although several threads work at once.

## unreachable_

The items this pass skipped as unreachable, handed to the controller at the end next to the
plan (SyncPlan.md#UnreachableItem). An unreachable side is not an error in itself - a backup
disk is often not plugged in on purpose - so the item decides
(SyncItem.md#warn_if_unreachable_): with the warning on, the log line is a warning and the
backup proof records the run that could not happen, because the user declared the drive must
be there; with it off, an info line is all that remains and the proof stays silent. The
daemon has only the log, so the level is decided here. The list is filled where the
once-per-instance guard above lets the line through, so a continuous run does not grow it
pass after pass.

## stop

Public, not only for SyncControler: the cancel tests call it from a second thread while a
SyncFile is copying, which is exactly what the GUI's Stop button does through the controller.
It only requests the stop of the running instance (#stop_request_), which every copy loop
checks between two blocks through the stop scope of its thread (#StopScope); nothing waits
here.

## owned_

The one run of the process belongs to owned_; create() and destroy() are the only ones that
write it. this_ stays beside it and is not a second owner: the threads of the run read it
without a lock (report_file(), note(), stream_helpers()), and the destructor clears it only
after the thread is joined, so that those threads find the run until they have ended - owned_
is already empty then.

create() ends a run that is still there before it starts the next. With the plain pointer
before, a second create() left the first run alive with nobody to end it. A run that nobody
destroyed is ended when the program ends instead of being left to the system with its thread
running; Logging and Config, which the destructor reaches, create themselves again should
they have gone first.

## stop_request_

The stop request of this instance and the only one there is: its threads carry the token
(#StopScope), and no process-wide flag stands next to it. It is a stop source of its own and not the one inside thread_: the pass, the workers of the pool and stop() on a
foreign thread all read it, and the thread's own source would be read by the starting thread
while the constructor is still assigning thread_. The destructor requests the stop and joins
by hand, because the thread uses members that are declared after thread_ and would otherwise
be gone before the thread has ended.

## no-proof-for-counting-passes

Counting passes touch nothing and have nothing to prove or report; without a directory to write
to there is nowhere to put a proof either.

## record_last_run

Every real pass collects its report, with or without a proof: whether source and target were
reachable, how many errors there were and the first of them go into the live item in Config,
where the assistant reads them (ConfigSummary). Not persisted - it describes this program's
runs. The proof is written as before, only for items that ask for one.

## status-of-a-whole-pass

The same outcome is also recorded with the time of day in the item's status file
(ItemStatus.md#record), which the main window shows and which outlives the process. A pass that
was stopped half way is not recorded: it found no error, but "synchronised just now" would be
said of an item whose files were not all looked at.

## prune_generations

After a real pass of an item that limits its earlier versions the whole target is trimmed
(Generations.md#prune_target), at most once an hour per item: walking a tree, and on a server
listing every directory, is too much for every pass, and what a pass itself replaces is trimmed
on the spot anyway. A changed limit is acted on with the next pass. Not after a pass that
could not reach a side, found the target write-protected or was stopped.

## encryption-refused

An item that asks for an encrypted target but cannot have one (TargetEncryption.md#refusal)
is not run at all and reports why, as one error of the pass.

## schedule

An item with a schedule (Schedule.md) is passed over by the continuous synchronisation while
the schedule does not allow the present time - in the GUI and in the background service, which
run the same loop. A pass the user starts by hand, a preview and a count are not held back:
they are what the user asked for just now. The check stands before everything else, so an item
outside its schedule is neither probed for reachability nor reported.

## StopScope

Every transfer loop asks stopping(), and stopping() answers for the thread that asks: from
the stop token of the StopScope that lives on that thread, and with yes on a thread that has
none. A synchronisation puts the token of its instance (#stop_request_) on its own thread and
on each worker while it runs an item; a helper of a segmented transfer gets the token of the
item it helps (SyncFileSsh.md#helper-stop). Work that transfers files outside a
synchronisation - restoring an encrypted target (RestoreTree.md) - opens a scope with a token
of its own, so it runs whether a synchronisation is running or not and is stopped by its own
caller alone. Scopes nest; the one opened last answers until it ends. current_stop() hands
the token of the calling thread on, for a thread that is to share it.

There is no process-wide flag: one that says "stopped" while nothing runs has to be reset for
each run, and a stop source cannot be reset, only replaced - which no thread may do while
others read it. An abandoned item (CopyLog.md#abandon) counts as stopping as before.

## snapshot-vs-config

i is this pass's snapshot copy (see operator()()), not the item held by Config - update
last_sync there so the next pass's snapshot sees it.

## progress_

What the progress dialog shows (SyncProgress.md#SyncProgress). Every item opens a lane when
its pass begins and closes it when the pass ends, whatever way it ends - the lane is held by
an object on the stack of the pass. In between the sync classes report through the static
calls report_file() - before a file is copied, with its size - and report_copied_bytes() -
after every block; both find the lane through the run of their thread (#item-run) and do
nothing on a thread that runs no item, such as a test that drives a sync class directly.
The controller hands snapshots to the dialog.

## worker-exceptions

run_sync_item() catches what the sync classes throw. Should anything else leave the pass of
an item on a worker, it is reported like a pass that broke off (#pass-aborted) and the item
still counts as finished: the coordinator waits for every item it started, and an item that
never reported back would hold the pass for ever. With one item at a time the exception
reaches operator()() as it always did.

## log-context

Items that run side by side write their log lines in between each other. On a worker every
line therefore carries the name of its item (Logging.md#LogContext), so the log, the summary
after "synchronise once" and the assistant can tell them apart. With one item at a time the
lines of an item stand together and stay as they were.

## unreachable-reason

Why a side could not be reached is kept by the check (CheckPath.md#refusal) and stands in
the message in brackets. Three reasons are not the expected state of a target that is not
always there: a refused login, an expired sign-in and a server whose key or certificate is
not accepted need the user and do not mend themselves. They are reported whatever the item says about warnings, where they used to
disappear into "not reachable" - with the warning off, in an info line of the log.

## preview

A SyncType::Preview pass is a counting pass that records what it would have done: it
touches nothing, writes no proof and leaves last_sync alone (touches_nothing()), and
sync_items() installs plan_ for its duration so SyncFile reports its decisions into it (see
SyncPlan.md#SyncPlanGuard). The pass hands the plan to the controller next to the file count
when it ends; the GUI takes it from there on its timer, the same way it takes the count.

## preview-ignores-the-pause

A preview answers "what would a run do now", so it must not skip the items whose pause
since the last run has not elapsed: right after a run the user would see "nothing to do"
for an item that has plenty to do as soon as the pause is over. Only the real runs honour
the pause.

## sync-state

A two-way item runs with the state of its last pass (SyncState.md#SyncState): the keeper
reads it before the pass - or starts an empty one for the first pass - hands it to the sync
classes and writes it back when it goes out of scope, which is also the way out when the pass
throws, so what the pass recorded up to the exception is kept. Only passes that touch
something write; the preview reads the state so that it plans the deletions a run would make,
and the counting pass does not load it at all - the count is a range for the progress bar
and must not pay for 100 000 entries. One-way items carry no state between passes; one that
deletes in the target gets a state for the pass only (pass-only-state). The number of files a
kept state knows goes into the item's LastRun, so the assistant can say that the two-way sync is
tracking deletions (ConfigSummary.md#known-files); a pass-only state tracks nothing between
passes and leaves LastRun without that number.

## write-protected

Before an item runs, the sides it writes to are asked whether their drive takes writes
(FilesystemUtil.md#read_only_filesystem): the target always, the source of a two-way item
too. A read-only one is a single error that names the side, and the item is left alone -
instead of one failed copy per file, and instead of "disk full" on media that report no free
space because they have none to give. It is an error of every pass, like any other failed
one, and the pause until the next pass counts as usual. A side on an SFTP server is asked
through the server (SyncFileSsh.md#ssh_read_only_filesystem); WebDAV and cloud stores cannot
be asked. The source is only asked where it is written to: for two-way, and for a move from
a local source. A drive that turns read-only during the pass is found out by the first write
(CopyLog.md#abandon), on a server too (SyncFile.md#remote-copy-failure-reason). Counting writes nothing and is not held back.

## preview-of-a-protected-item

The preview asks the same question as the run, since it answers "what would a run do now":
for a read-only side the answer is "nothing", and a plan full of copies would promise what
the run then refuses. The item gets no steps, and the reason travels as a note (notes), which
the preview shows whatever the message filter says. Nothing goes into the log or a report -
a preview is not a failed pass. A move from a read-only source is planned as the copies it
will be (SyncBase.md#moves_), with the note that the source keeps its files.

## move-from-a-protected-source

A moving item whose source is read-only - the camera card with its switch set - still copies:
the files are safe in the target, which is most of what was asked. The source is not touched
(SyncBase.md#moves_) and the pass says once that the files were copied but not removed, where
every file used to be an error of its own, again with each pass that tried to finish the move.

## vanished-target

To the state of a two-way item a file that was there last time and is gone now was deleted,
and the deletion travels to the other side. That is right for a file and for a directory
inside the item, but not for the root of the target: when the whole target is gone - the
folder was renamed or moved, the share was set up anew, a drive came back empty under the old
path - the state would read every file as deleted there and empty the source. Nobody deletes
a synchronisation by removing its target folder. So a target root that is missing while the
state knows files is taken for new: the pass starts over with an empty state, says so in a
warning, creates the target and fills it from the source. Nothing is deleted, and the state
written afterwards is as good as any. The old state file is replaced only when that pass
records something, so a check that failed for a passing reason costs nothing.

For a File item the root is the directory the target file lies in; a target file that is
merely missing from its directory was deleted and is treated as such. When the target of a
File item bears another name than the source file it may name a directory, and then the
missing path itself counts. Behind SSH the directory is asked for once per pass and only for
Dir and Tree items. A missing source needs none of this, it makes the item unreachable
(CheckPath.md#reachability-rules).

## pass-only-state

A one-way item with delete_in_target empties its target as readily as a two-way item when the
source turns up empty - a music folder on a disk that is not mounted, mirrored to the phone. So
it runs with an empty state that is never read or written (SyncState.md#pass-only): its
deletions are put off to the end of the pass like those of a two-way item
(SyncFile.md#deferred-deletions) and pass the same mass-deletion check, approval from the
preview included (SyncBase.md#mass-deletion). Without delete_in_target a one-way pass deletes
nothing and needs no state.

## complete-pass

forget_unseen() drops every entry the pass did not visit, and that is only right after a pass
that visited everything: a stopped pass or one that threw leaves the unvisited files in the
state, or the next pass would take every one of them for new on both sides.

## mass-deletion-approved

The one run that may carry out a mass deletion (SyncBase.md#mass-deletion) is the single run
the user starts from the preview, and the GUI says so when it creates that Synchronize. The
flag is per instance and reaches the pass through the state's notebook
(SyncState.md#mass-deletion-approval); the daemon creates its Synchronize without it.

## notes

What a pass has to tell the user whatever the message filter in the settings says - so far the
refusal of a mass deletion (SyncBase.md#mass-deletion). The log and the proof get the line as
well, but the box after "Einmal synchronisieren" shows log lines only through the user's
Fehler/Warnung/Info filters, and a user who switched the errors off would never learn why
nothing was deleted. The notes travel to the controller next to the plan and the unreachable
items; note() is static like report_copied_bytes(), since the sync classes know no instance.
A note from an item goes into that item's outcome (#item-outcome); one from anywhere else -
the pass itself (#pass-aborted) - goes into the engine's list under a mutex.

## pass-aborted

An exception that no item caught ends the whole run. It used to go into the log as "fatal"
and nowhere else, so the GUI showed a run that had simply finished. It is now also a note of
the pass with the level Error, which the controller hands to the GUI like every other note.

## ssh-sessions

Every SSH operation of the sync classes used to open its own session - connect, host key,
login, SFTP channel - so a tree of a thousand files cost thousands of logins per pass, and a
server with fail2ban could take the daemon for an attacker. A pass now runs inside an
SshSessionScope (SftpConnection.md#SshSessionScope): the first operation on an account logs
in, every later one of the same pass on this thread shares that session, and the scope's end
closes it. One scope per pass rather than per item or per process: a pass is the unit the
user thinks in, and a session that is reopened every minute heals from a dropped line by
itself. The scope sits next to the plan guard, so the check of the paths and the inspectors
it uses share the session too.

Every item opens a scope of its own on the thread that runs it (#parallel-pass). With one
item at a time that scope is nested in the pass's and changes nothing; on a worker it is the
outermost one, so an item there logs in once per account and pass. Sessions never travel
between threads.

## watcher_

A continuous run watches the local directories of every enabled item that asks for it
(SyncItem.md#watch_changes_) with a ChangeWatcher built once at the start of the run: the
source and the target as long as they are local, the parent directory for a file item, the
whole tree for a tree item. SSH sides cannot be watched and stay with the tick. Items that
appear in the configuration while the run goes on are not watched - the GUI adds items to a
running configuration, the daemon restarts the run on a reload - and run on their tick, which
is what they did before. The log names every watched item once, so a user who wonders why a
change arrived at once, or did not, finds the answer there.

## due

An unwatched item is due when its pause has elapsed (pause_elapsed), as it always was. A
watched item is due when a change was seen and has settled - no further event for
SETTLE_TIME, so that a program writing a file in several steps is not caught halfway - or
when WATCHED_SCAN_INTERVAL has passed since its last pass, the safety net for the events a
watcher can miss: an overflowed queue, a network drive that reports nothing, a change that
came in during the pass. The pause does not apply to a watched item: "at once" is what the
option promises, and the loop's one-second tick plus the settle time already keep a file that
is saved every few seconds from running a pass per keystroke. After the pass the watcher
forgets only the changes from before the pass started. A change that arrives during the pass
cannot be told apart from the pass's own copies into the watched target, and the pass may have
listed its directory before it came, so it leads to one more pass once it has settled. That
pass finds nothing to do, writes nothing and so ends the chain; forgetting everything instead
would leave a file saved during a pass to the ten-minute scan. An unwatched item - no local
side, the option off, the platform's limit reached - is due by its pause alone, as before.

## device-items

An item whose source or target is a phone (Config.md#device-accounts) runs only while the
phone is serving its SFTP server (DeviceLink.md#serve): at any other time the phone is
unreachable by design, not by fault, so the item is skipped silently rather than reported as
unreachable on every tick. While the phone serves, the item ignores its pause - the phone
decides when a pass happens, and it asked for one. After each such item the link is told
(DeviceLink::item_passed), so that it can report progress and send the phone its "done".

## device-filter

A run created for one device (DeviceLink.md#serve, when no other run is active) passes that
device's items only: the phone is waiting with its server open, and a full pass over a slow
backup disk would make it wait for nothing of its own.

## finished

Set at the very end of operator()(): a run without a controller - the device pass - has no
other way to tell its owner that the thread is done, and joining it would block the progress
messages the link sends meanwhile.

## computer-items

The rules for phones (#device-items) do not hold for a paired computer: it does not ask for a
pass, it is simply there or not. Its items run on their own schedule and are reported as
unreachable like an item on a server that does not answer.

## item-run

One item of one pass: the copy of the item the pass works with (#snapshot-vs-config), its
memory (#item-memory) and what the pass of the item brings back (#item-outcome). The runs of
a pass are put together by the thread of the pass and stay in one vector until every item
has finished; each is handed to exactly one thread. While that thread works, a thread-local
pointer names the run (CurrentRun), which is how the static calls of the sync classes -
note(), set_progress_message() - find it without knowing an instance or a thread.

## item-outcome

What the pass of an item has to hand back: the files it counted, the steps of a preview, the
"not reachable" entry and the notes. An item fills an outcome of its own instead of the
lists of the engine, so items that run at the same time share nothing and need no lock. When
all items have finished, the thread of the pass puts the outcomes together in the order of
the configuration - not in the order the items finished - so a preview, the messages and the
list of unreachable items read the same whether the items ran one after the other or side by
side.

## count_files_

The files of the items that have finished. Each item counts into its outcome and adds the
number when it is done. The progress keeps a count of its own (SyncProgress.md#files_done),
which also knows the files of the items still under way.

## wanted

Whether an item takes part in this pass: enabled, allowed by its schedule (#schedule), served
by its phone (#device-items) and due (#due, #preview-ignores-the-pause). With one item at a
time this is asked right before the item is run, as it always was, so an item that became
due while its predecessor was copying still runs in the same pass. With workers it is asked
for all items when the pass begins: only then is it known which items compete for the
workers, and a worker is not kept busy with finding out that nothing is due.

## parallel-pass

With the switch on (ParallelSync.md#worker_count) the items of a pass are run by a pool of
workers. The thread of the pass stays the coordinator: it starts, in the order of the
configuration, every waiting item that may run next to the ones under way
(ParallelSync.md#admits) while a worker is free, waits until an item finishes, and tries
again - until nothing runs and nothing can be started. An item that has to wait for another
one keeps its place; items behind it that touch nothing may run first.

A whole item runs on one worker, from the check of its paths to its proof. That is what
keeps the per-thread designs intact that the sync classes rely on: the report
(CopyLog.md#SyncReportGuard), the plan, the SSH sessions (#ssh-sessions) and curl's handle
all belong to the thread that runs the item.

A stop request starts nothing more; the items under way end at their next block, as with one
item at a time, and the coordinator waits for all of them before the pass is over. The
arbiter (SyncArbiter.md) is held by the coordinator for the whole pass, as before.

Switched off, the same code runs the items in turn on the thread of the pass and no pool
exists.

## notify-under-the-lock

A worker reports its item as finished and wakes the coordinator while it holds the mutex, so
that the coordinator cannot run on - and in the end destroy what the worker still uses -
between the two.

## pool_

The workers, created with the first pass that needs them and kept for the passes that follow:
a continuous synchronisation does not start threads every second. The pool is replaced when
the number of workers in the settings has changed - when no item is under way, since
replacing it waits for its tasks.

## continuous-rounds

A continuous synchronisation with workers has no passes that end. A pass waits for all its
items (#parallel-pass), so a backup of hours would keep a folder that is due every minute
waiting just as long. Instead the coordinator goes round once a second, or as soon as an item
has ended (#round-wait): it takes the outcomes of the items that have ended (#item-outcome),
and starts every item that is due (#wanted), is not under way itself and may run next to the
ones that are (ParallelSync.md#admits), while a worker is free. The runs live in a list of the
coordinator, which only it changes; a worker knows its own run and reports its end under the
lock of the pass. A pass that is asked for once - synchronise once, the preview, counting -
keeps its end, and so does the continuous synchronisation with one item at a time. Switching
the workers off in the settings takes effect when the items under way have ended; until then
the rounds go on.

## taking-turns

Among the items that are due the one that was started longer ago goes first, in the order of
the configuration among equals. In that order alone, an item that is always due would be
started again in the very round it ended and keep an item that must not run beside it waiting
for ever.

## round-wait

The wait between two rounds ends early with a stop request - the wait takes the stop token,
so the request needs no notification - and when an item has ended: a
worker counts the end and notifies under the lock of the wait (#notify-under-the-lock), so an
item that waited for that one starts at once and not a second later. The count is compared
with the one seen last, so an end that comes while the round is at work is not lost.

## yield-to-the-program

The service takes its turn (SyncArbiter.md#acquire) when it has something to start and gives
it back when nothing is under way, each round as it did after each pass. With an item under
way it cannot give the turn back, but it starts nothing new once the program has announced
itself (SyncArbiter.md#yield_requested); the turn then runs out with the items under way. The
program waits a limited time only, so an item that takes longer than that runs beside the
program as it could before.

## rounds-end

Whatever ends the loop - a stop, an exception - the items under way hold references to their
runs and to this object. operator()() therefore waits for them and takes their outcomes
before it reports the end. They end at their next block, as the items of a pass do.

## stream-helpers

What a file that is transferred in segments needs to call helpers
(SegmentedTransfer.md#Helpers): the pool of the workers and the number of further connections
the account bears at the moment (ParallelSync.md#free_streams) - none while a task waits for
a worker, because an item that is due goes before a helper. Only an item that runs on a worker
gets helpers; with one item at a time there is no pool to take them from, which the thread
knows by a mark of its own. The count is asked again after every segment, so a helper leaves
when the coordinator has started another item on the account meanwhile; until its segment is
through the account then carries one connection more than its bound. The function for the
count holds this object, which is safe because it is only called while the item's own thread
is inside the transfer.

## test-hooks

For ParallelSyncTests: a function that is called on the thread of an item before the item is
run, so that a test can make items meet or hold one back, and the engine's own count of the
items that were under way at once and of those that were started. The hook is set while no
synchronisation runs.

start() is for tests that run a sync class directly on their own thread, without a
Synchronize: it opens a stop scope (#StopScope) on the calling thread with a fresh stop
source, and stop() requests that source as well, so a test can stop such a run from a second
thread. The scope belongs to the thread that called start() alone - a thread of the engine
that lacked its scope would stop at once in the tests as it would in the program.

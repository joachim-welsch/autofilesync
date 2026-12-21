# ParallelSync

Module comment for the module `afs_core.parallel_sync` (ParallelSync.cppm / ParallelSync.cpp).

## parallel_sync

The rules of running several sync items at the same time: how many workers there are and
which items may be under way together. Nothing in here runs anything or keeps a state - the
functions only read the items they are given and the configuration - so every rule can be
tested as a table. Synchronize asks them and does the running
(Synchronize.md#parallel-pass). The concept is doc/PARALLEL-SYNC-CONCEPT.md.

## automatic_workers

The number used when the user chose none: the physical cores (CpuTopology.md#physical_cores),
but at least two - otherwise the switch would do nothing on a small computer - and at most
eight. A synchronisation mostly waits for drives and the network rather than computing, so
the cores are an orientation and an upper limit, not a measure; more than eight items at a
time help no drive and no line.

## max_workers

The largest number the user can choose on this computer: its hardware threads, never less
than the automatic number and never more than 32.

## worker_count

What a pass runs with. Switched off it is 1, whatever number is stored: the items then run
one at a time in the order of the configuration, on the thread of the pass itself - the
behaviour from before there were workers, and the same code. Switched on, a stored 0 is the
automatic number, and a stored number is kept between two and max_workers(): one would be
"off" under another name, and a configuration from a larger computer must not start more
threads than this one allows.

## Place

One side of an item as the rule compares it: the account ("" for the local file system) and
the steps of the path below it. An item without a path on a side has no place there.

## resolved

Local paths are compared after links in them were resolved, as far as the path exists
(weakly_canonical), so that two spellings of one directory are one place. Where that fails,
the path is only normalised. Paths on a server are normalised and nothing else: resolving
them would need the server, and the rule has to answer without a connection.

## letter-case

Windows and macOS take "Fotos" and "fotos" for one directory, so the steps are compared in
lower case there. Where the file system does tell them apart this only costs speed: two items
that could run together run one after the other.

## overlap

Two places touch when they belong to the same account and one path is the other or lies
below it - compared step by step, so "fotos2" is not below "fotos".

## may_run_together

Two items may run together unless one of their places touches one of the other's. The rule
deliberately does not ask which side is read and which is written: an item that only reads
its source should not read the half written target of another item either, and with "delete
after copying" or two-way items a source is written as well. When in doubt items run one
after the other - that is always right, only slower.

A local path and a path on a server never touch, although a server may show a local
directory: the rule cannot know that. Two items that reach one directory this way were
already able to run against each other before - one in the GUI's pass, one on the other
computer.

## links

An item that follows links (SyncItem.md#symlink_mode_) can reach any local directory through
one of them, and which ones is only known while it runs. Such an item therefore never runs
together with another item that has a local side.

## admits

Whether an item may be started next to the ones that run: it may run together with each of
them, and none of its accounts is busy. An account serves two items at a time - servers limit
the sessions of a login (sshd's MaxSessions), fail2ban counts logins, cloud stores throttle a
user - and a phone one, since it serves a pass over a single link (Device.md#serving).
The limits are constants rather than settings: a number per account is nothing a user should
have to find out.

## free_streams

How many more connections the account bears beside the items that are running on it: the
limit of the account (#admits) less the items that use it. A file that is transferred in
segments calls helpers within that number only (Synchronize.md#stream-helpers), so the
connections of an account stay within the same bound whether they belong to items or to the
streams of one file. For a phone there is never one.

## segment_policy

The policy for transfers in segments (SegmentedTransfer.md#SegmentPolicy) with the transfer
limit of the settings, so a transfer that runs at the limit gets no further stream. The tests
set a policy of their own, with small sizes, before they start a synchronisation.

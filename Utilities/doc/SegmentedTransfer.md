# SegmentedTransfer

Module comment for the module `utilities.segmented_transfer` (SegmentedTransfer.cppm / SegmentedTransfer.cpp).

## Segment

A piece of a file: where it begins and how long it is. segments_of() cuts a size into pieces
of the given length, the last one shorter; together they cover the file without a gap or an
overlap.

## SegmentPolicy

When a file is transferred in segments and when a further stream is called. A file is
segmented from min_size on. A helper is called only when what is left would still take
min_remaining at the rate measured - for a file that is nearly through, opening another
connection costs more than it brings - and not when the transfer already runs at
AT_THE_LIMIT_PERCENT of the rate limit: the limit is the bottleneck then and a second stream
would only share it. A helper has gained when the rate of all streams together rose by
gain_percent. The numbers are the defaults of the concept and not measured yet on real lines;
they stand here in one place so that a measurement changes one line.

## SegmentedTransfer

Transfers a file in segments, with helpers from a pool of workers when that pays. The thread
that calls run() - the owner - works itself: it takes the next segment, hands it to its
stream and takes the next one. A stream is whatever moves one segment - it gets the segment
and a function to report the bytes it moved - and belongs to one thread. Every segment is
handed out once, under a lock, to whoever asks next; run() is true when every segment was
moved. One segment that fails fails the whole transfer: nothing more is handed out and run()
is false. A stop request likewise hands out nothing more.

## Helpers

Where further streams come from: the pool, a function that opens a stream on the helper's own
thread - a helper needs a connection of its own, a connection never changes its thread - and
a function that tells how many helpers may work at the moment. A helper is called with
try_submit() only (WorkerPool.md#try_submit), so a pool that is busy means no helper and
never a wait. A helper that cannot open a stream leaves and the transfer goes on without it.
After each segment a helper asks whether it is still wanted and allowed and leaves if not;
the segments it did not take stay for the others. open and allowed are copied into the
helper's task and must hold whatever they need by value: the task may start when run() has
returned; it opens no stream then (#owner-waits).

## trial

The transfer begins with one stream. After each of its own segments the owner knows the rate
of all streams together during that segment. If the rest is worth it (#SegmentPolicy) and a
helper is allowed, it calls one and puts it on trial: the next segment is left out, since the
helper is still connecting, and the one after decides. If the rate has risen enough the helper
stays and the next one is called against the new rate; if not, one helper is sent away and
nobody is called any more. Whether several streams help depends on what holds the transfer
back - they do when it is the window of each stream over a line with a long delay, they do not
when it is the bandwidth - and that is measured here, not assumed.

## shared-state

What owner and helpers share lives in an object they all hold: a helper's task may start
after run() has returned and finds the transfer closed then, instead of a dead reference.

## owner-waits

Before run() returns it closes the transfer - nothing is handed out any more - and waits for
the segments that are under way and for every helper that has joined to open, use and close
its stream: a helper joins under the lock before it opens, so after run() no stream is open
and none is opened any more. The caller may then rename or remove the file the streams wrote
to, which Windows refuses while another handle is open. It never waits for a helper that has
not joined: such a helper may still sit in the queue of the pool, behind the very task that
waits, and finds the transfer closed when it starts.

## exceptions

A stream that throws counts as a failed segment; the segment is reported back by an object on
the stack, and the owner still closes and waits before the exception leaves run().

## transferred

The bytes all streams have reported so far, for the progress display of the owner.

## Stats

What happened, for tests and logging: the most streams that had a segment under way at once,
how many helpers were sent away after their trial, and how many segments helpers moved.

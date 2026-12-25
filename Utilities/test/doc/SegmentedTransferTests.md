# SegmentedTransferTests

Module comment for the tests of `utilities.segmented_transfer` (SegmentedTransferTests.cpp).

## eager

A policy for small test files: a kilobyte per segment and no minimum time, so a helper is
called after the first segment whatever the rate.

## Record

Notes which segment was moved and on which thread. Every offset must be there once, and the
number of threads tells whether anybody helped.

## policy

The defaults of the concept: 64 MiB, 30 seconds, 20 percent, and no helper for a transfer that
runs at its rate limit.

## helpers

Streams that take ten milliseconds per segment stand for a slow line that each stream has to
itself: helpers come, and still every segment is moved exactly once.

## busy-pool

The only worker of the pool is held by another task. No helper comes and the owner must not
wait for one (SegmentedTransfer.md#owner-waits).

## no-stream

A helper whose connection cannot be opened: the transfer goes on with the owner alone.

## failure

The helper's first segment fails - the first, because a helper may be sent away after its
trial, and with one report per segment the measured gain of these tiny streams is too coarse
to count on a later one. The transfer is failed as a whole and the owner stops
taking segments, long before the 200 are through.

## stop

After the stop nothing is handed out, and when run() has returned no segment is under way any
more: the count of moved segments does not grow afterwards.

## no-gain

All streams share one lock, as if the bandwidth were the limit: a second stream brings
nothing. The helper is sent away after its trial and no further one is called. A segment
holds the line for 50 ms, long against what a busy computer with two processors takes from a
thread now and then: with segments of 4 ms one delayed segment before the helper came made
the same rate afterwards look like a gain of 20 percent, and a further helper was called.

## gain

Independent streams multiply the rate: the helpers stay and more are called, up to the number
allowed.

## allowed

The permission for helpers is withdrawn in the middle. A helper finishes its segment and takes
no further one; the owner moves the rest.

## steps

The test streams report their bytes in eight steps per segment, as a real stream reports
every block. With one report per segment the rate of a short window jumps by whole segments,
and under load a helper that doubles the rate was now and then judged to bring nothing - the
full test run showed that once. The test of the gain also takes longer segments for the same
reason: the windows it judges by are then long against the jitter of the machine.

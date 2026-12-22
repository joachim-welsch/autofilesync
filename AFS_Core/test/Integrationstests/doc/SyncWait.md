# SyncWait

Module comment for the test helper that waits for a run (SyncWait.h).

## wait_finished

Waits until a Synchronize run says it is finished (Synchronize.md#finished), at most for the
patience given, and answers whether it is. A test that reads what a run left in the object -
its plan, its notes, the items it could not reach - must wait this way and not for a fixed
time: the run writes these until it ends, and a test that read after 400 ms raced with it
whenever the machine was slow. ThreadSanitizer showed that for seven tests. A template, so
that the header needs no import.

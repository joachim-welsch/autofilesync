# WorkerPool

Module comment for the module `utilities.worker_pool` (WorkerPool.cppm / WorkerPool.cpp).

## WorkerPool

A fixed number of threads that are started with the pool and wait for tasks. Made for work
that takes seconds to hours - a synchronisation, a transfer - so the queue is a std::deque
under one mutex and deliberately nothing cleverer: it is never what holds the work up, and a
mutex can be shown to be right. A pool has at least one worker, whatever number is asked for.

A task is a MoveOnlyFunction (std::move_only_function where the library has it), so it may
own what cannot be copied. Tasks are started in the order they were submitted.

The pool is general: it knows nothing about synchronisation and offers no results. Who
submits a task and needs its outcome lets the task put it where the submitter waits for it.

## exceptions

A task must not throw; one that does anyway is caught and logged, and the worker goes on with
the next task. An exception that left the function of a std::jthread would end the program.

## try_submit

Takes the task only if a worker is free for it now - counting the tasks that already wait -
and returns false otherwise, without queueing. This is the way for a task to ask for help
from inside the pool: it never waits for a worker that may not come, so tasks that all wait
for each other's helpers cannot block the pool. The caller keeps the work it could not hand
over and does it itself.

## wait_idle

Returns when no task waits and none runs. A finished task is destroyed before it stops
counting as running, so what it owned is released by the time wait_idle() returns. Only
meaningful for a caller that knows nobody else submits meanwhile.

## destruction

The destructor asks every worker to stop and joins them all: a task that runs is finished -
the pool never cuts work off, the task has to watch its own stop signal - and the tasks that
still wait are dropped unrun. Whoever destroys the pool has to have waited for the tasks
whose outcome matters.

## member-order

workers_ is the last member, so the threads are gone before the mutex, the conditions and
the queue they use are destroyed - also when the destructor body is not what ends them, as
with an exception out of the constructor.

## queued

Whether a task waits for a worker. A helper that a transfer called in (SegmentedTransfer.md#Helpers)
asks this and makes room: the task that waits was planned, the helper only volunteered.

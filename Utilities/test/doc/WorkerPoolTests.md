# WorkerPoolTests

Module comment for WorkerPoolTests.cpp.

## patience

How long a test waits for something that must happen. A pool that works meets every
expectation within milliseconds; the limit only keeps a broken pool from hanging the test
run, and the test then fails on the expectation instead.

## Meeting

Tasks arrive and wait until the expected number is present. Two tasks that are run one after
the other can never meet: the first waits for the second, which is not started before the
first returns. So a meeting that takes place proves that the tasks ran at the same time,
without any assumption about how long something takes.

## TwoTasksRunAtTheSameTime

See Meeting. With a pool that ran its tasks in turn, both would give up after the patience
and the count would be 0.

## AThrowingTaskDoesNotEndItsWorker

An exception that leaves the function of a std::jthread ends the program. The pool has one
worker here, so the third task can only run if that worker survived both kinds of exception -
one derived from std::exception and one that is not.

## TrySubmitTakesATaskOnlyForAnIdleWorker

try_submit() is how a task asks for help without ever waiting for it
(WorkerPool.md#try_submit): the task is refused while the only worker is busy and taken once
it is idle again. The refused task must not run later either.

## destruction

The pool is destroyed while one task runs and one waits. The running one is finished - a
copy is never cut off by the pool - and the waiting one is dropped: whoever destroys the pool
no longer wants its work (WorkerPool.md#destruction).

## move-only

The task type is std::move_only_function, so a task can own a std::unique_ptr - a session, a
file - instead of sharing it.

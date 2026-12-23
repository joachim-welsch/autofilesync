# StopWait

Module comment for the module `utilities.stop_wait` (StopWait.cppm / StopWait.cpp).

## passed

Waits for the given time and returns true when it passed. A stop request ends the wait at once
and makes it return false, also when the request was already made before the call. This is for
loops that have to poll something no condition variable announces - the state of another
process, a file on disk - and must still end without delay: `sleep_for` would hold a stop back
for the rest of the interval. A token that can never be stopped makes it a plain wait.

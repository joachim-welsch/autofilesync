# SyncControler

Module comment for the partition `afs_core.synchronize:controler` (SyncControler.cppm / SyncControler.cpp).

## set_sync_finished

GUI updates (ProgressDialog) must happen on the GUI thread; onTimer() polls sync_finished()
there and closes/deletes the dialog itself.

## stop_sync

Blocking: asks the worker thread to stop and returns when it has reported its end. It waits on
the state itself (set_sync_finished() notifies), so it returns with the end and not up to a
polling interval later.

## request_stop

Non-blocking half of stop_sync(): signals the worker thread to stop and returns immediately,
letting the caller wait however suits it (e.g. ProgressDialog::OnCancel() needs to keep pumping
the GUI event queue while waiting, which this class has no business knowing about).

## plan_

The plan the last preview pass collected, handed over by the worker thread before it marks
the run as finished and taken by the GUI thread afterwards (take_plan()), so the two never
touch it at the same time - the same hand-over as count_files_. unreachable_ travels the same
way for every kind of pass (Synchronize.md#unreachable_).

# ScheduleTests

Module comment for ScheduleTests.cpp.

## ScheduleRunTest

One item whose schedule does not allow the present time, with a file waiting to be copied.

## excluding_now

A window that starts in two hours and lasts one, taken from the local time, so the test holds
at any time of day.

## window

A window within a day includes its first minute and excludes its last (Schedule.md#window).

## midnight

22:00 until 6:00 on Friday: Friday evening and Saturday's early hours are allowed, Friday's
early hours and Saturday evening are not; and the week wraps from Sunday into Monday.

## normalized

Times beyond a day wrap, a schedule without days gets all of them, and an item never holds an
invalid one (Schedule.md#normalized).

## continuous

The continuous synchronisation runs for a second and a half and copies nothing
(Synchronize.md#schedule).

## single

"Einmal" copies the file although the schedule does not allow the time.

## time_for

The pure rule of TransferLimit.md#time_for, including a file of 40 GiB.

## pace

Blocks of one file add up to the time the limit allows; a following file is paced whether its
counts are smaller or larger than the last file's, which is the case an earlier version let
through unlimited; a pause before a block earns no credit; without a limit nothing waits.
Synchronize::start() clears a stop request an earlier test may have left, which would end
every wait at once.

## pace-in-sum

The limit is the user's line, not a thread's: two threads that each transfer 30 kB at
100 kB/s need 0.6 s together (TransferLimit.md#pace). With the state per thread that an
earlier version kept they were done after 0.3 s, at twice the limit. The pause before the
start lets the time the test before has paid for run out, so the measurement starts from
now. The two threads open a stop scope with the token of the test thread
(Synchronize.md#StopScope): without one a thread counts as stopped and pace() does not wait.

## left-as-found

The two tests without a fixture fill Config. ScopedConfig.md#ScopedConfig empties it before and
after them also when an assertion ends the test early, and the file of the round trip lies in
the scratch directory, which is removed after every test.

## single-days

The dialog switches one day at a time (Schedule.md#weekdays): switching a day off leaves the
others as they were, and switching on a day that is already on changes nothing.

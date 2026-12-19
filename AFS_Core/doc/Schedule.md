# Schedule

Module comment for the module `afs_core.schedule` (Schedule.cppm / Schedule.cpp).

## Schedule

When an item may be synchronised on its own: a window of the day and the days of the week.
Not limited by default, so an item without a schedule behaves as before. A plain value type
that is asked with a day and a minute, so every rule can be tested without waiting for a
clock.

## window

Minutes of the day, start included and end excluded. A start after the end is a window across
midnight; its hours after midnight belong to the day the window began on, because that is what
a user means by "Friday night". Equal start and end mean the whole day - an empty window would
be a second, hidden way of switching the item off.

## weekdays

One bit per day, bit 0 being Monday.

## allows

Whether a pass may start at the given day and minute. A pass that is running when the window
ends is not interrupted: half a pass helps nobody, and the next one would start over.

## local-time

The schedule is meant in the time of day the user's clock shows, so the system's local time is
used. On the night clocks change, a window may be an hour shorter or longer.

## normalized

What an item stores: times within a day, only the seven day bits, and all days when none is
chosen. A hand-edited configuration can therefore not hold a schedule that never allows
anything.

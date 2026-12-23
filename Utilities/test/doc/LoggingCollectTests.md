# LoggingCollectTests

Module comment for LoggingCollectTests.cpp.

## CollectingStopped

Collecting is process-wide state of the Logging singleton; a test that fails halfway must not
leave it on for the tests after it, so it is switched off and emptied when the test leaves
its scope.

## below-the-level

The point of collecting independently of the log level: the GUI shows the infos of a run on
request while the log stays at Error. The file proves the level still holds for what is
written.

## cap

MAX_COLLECTED in Logging.cpp; the number here is that constant, so a change there has to be
reflected here on purpose.

## context

A context (Logging.md#LogContext) stands in front of the text of every line its thread writes
while it lives - in the file and in the collected messages -, not in the lines of another
thread, and an inner context gives way to the outer one again.

## context-repetition

The same warning from two contexts is two warnings: each is written once. Only the third,
from the first context again, is a repetition and held back (Logging.md#report_again).

## parts

The lines the two log functions build from their parts (Logging.md#log): joined directly
after a narrow first text, with blanks after a wide one, a bool as a word and a point in time
as seconds. The line with the text literals is the one the overloads before got wrong.

# CalendarTime

Calendar times for texts: the conversions that std::format needs to write a time, in one
place. Before, twelve files each carried the same block with localtime_r or gmtime_r and its
Windows twin, followed by std::put_time into a stream.

## local

The wall clock time of this computer for a point in time, as a std::chrono::local_seconds that
std::format writes directly ("{:%F %T}"). It is the one place left that asks the C library,
with its two spellings for Windows and the others. std::chrono::current_zone() would need no
C library, but it was not taken: it ignores the TZ variable that localtime_r obeys, it throws
where the system has no time zone database, and the libc++ that builds the program under macOS
was not at hand to check. Should the C library fail to convert, the time is given as UTC
rather than not at all - the callers write log lines and file names.

The result is in whole seconds. A caller that writes milliseconds adds the rest itself:
local(second) + (time - second) keeps the type's precision and "%T" then writes "17:31:57.042".

## iso_utc

The time format of the cloud services (Google Drive, OneDrive, Dropbox, S3): UTC as
"2026-11-14T17:31:57Z". Reading accepts what follows the seconds, so the fraction and the Z of
"2026-11-14T17:31:57.000Z" do no harm, and gives 0 for a text that is no such time - the
callers treat 0 as "time unknown". A text too short to hold date and time is turned away
before std::get_time sees it, which with libstdc++ takes a date alone for a time at midnight. The seconds are computed from the calendar date with
std::chrono, which replaced timegm and its Windows name _mkgmtime.

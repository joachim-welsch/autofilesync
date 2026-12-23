# CalendarTimeTests

## zone

local() answers for the time zone of the process, which the tests cannot assume. Outside
Windows they set TZ for the length of a test and put back what was there, so the expected
texts are fixed and the test also shows that TZ is obeyed (CalendarTime.md#local). Under
Windows the C runtime reads TZ in another notation; there the comparison with the C library
remains.

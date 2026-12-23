# FileOperation

Module comment for the module `utilities.file_operation` (FileOperation.cppm / FileOperation.cpp).

## last_stream_error

The error behind a failed fopen() or fread(). On Windows the C runtime keeps the system's code
in _doserrno next to the errno it derives from it; errno alone would no longer tell a lock
from a missing right.

## open_for_reading

The open file or the reason why it could not be opened, never both and never neither: the
error is read from errno at once, before another call can overwrite it, and travels in the
result instead of a reference parameter that the caller had to supply and remember to check.

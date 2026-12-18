# FileOperation

Module comment for FileOperation.h / FileOperation.cpp.

## last_stream_error

The error behind a failed fopen() or fread(). On Windows the C runtime keeps the system's code
in _doserrno next to the errno it derives from it; errno alone would no longer tell a lock
from a missing right.

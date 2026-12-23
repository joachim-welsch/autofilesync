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

## FilePtr

A FILE that closes itself. The deleter is a type of its own, FileClose, not the address of
std::fclose: a function of the standard library may not have its address taken, and with the
function in the type the pointer needs no second word and cannot be built without it
(CHandle.md#Released).

Reading stays with the C functions on purpose. They leave the reason of a failure in errno,
from which last_stream_error() and reason_for_failure() tell a file that is locked from one
that is gone or from a medium that gives errors; a std::ifstream only says that it failed.

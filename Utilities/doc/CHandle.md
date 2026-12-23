# CHandle

A unique_ptr for what a C library hands out and wants back through a function of its own: an
SFTP file, an SSH key, a sampler. CHandle<sftp_file_struct, sftp_close> names the type and the
function once.

## Released

The deleter carries the function in its type, not in an object. A unique_ptr with a function
pointer as deleter (std::unique_ptr<T, int (*)(T *)>) is two pointers wide, has to be given
the function at every construction - also for an empty one, { nullptr, sftp_close } - and
calls nothing at all, or crashes, when it was built with a null deleter. With Released the
unique_ptr is one pointer wide, an empty one is written as {}, and the function cannot be
forgotten or mixed up.

The function is a template argument, so it must be one whose address may be taken. Functions
of the C++ standard library are not (std::fclose); FilePtr therefore has a deleter of its own
(FileOperation.md#FilePtr).

# MoveOnlyFunction

Module comment for the module `utilities.move_only_function` (MoveOnlyFunction.cppm).

## MoveOnlyFunction

A callable that may own what cannot be copied, such as a std::unique_ptr captured by a
lambda. Where the standard library offers std::move_only_function, MoveOnlyFunction is
nothing but that type.

## fallback

The libc++ of the macOS SDK (libc++ 22) has no std::move_only_function, and on macOS the
headers of the SDK are compulsory: they keep the ABI of the Homebrew libraries
(AFS_Core/cmake/AppleLlvm.cmake). There MoveOnlyFunction is a class of its own with the
part of the interface the project uses: empty construction, construction from a callable,
moving, `operator bool` and a non-const call.

It keeps the callable in a std::shared_ptr and calls it through a std::function, which
needs only the shared_ptr to be copyable. As MoveOnlyFunction itself cannot be copied, the
callable still has exactly one owner. A callable that is itself empty - a null function
pointer, an empty std::function - gives a non-empty MoveOnlyFunction here, unlike
std::move_only_function; nothing in the project builds one from such a callable.

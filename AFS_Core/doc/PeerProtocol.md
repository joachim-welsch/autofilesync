# PeerProtocol

Module comment for the module `afs_core.peer_protocol` (PeerProtocol.cppm / PeerProtocol.cpp).

## peer_protocol

What both ends of the link between two computers share: writing and reading the JSON lines
and the names of the reasons a request can be refused with. DeviceLink uses the same two JSON
functions for the lines it exchanges with phones (DeviceLink.md#protocol).

## json-output

Lines are assembled by hand and parsed with boost's property tree: boost's writer turns an
empty array into "" and quotes every number, and the few shapes are simpler to write than to
coerce. Bytes above 0x7f pass unchanged, so UTF-8 names stay as they are.

## reasons

A refusal names its reason as a word, not as the number of FileInfoResult: the two computers
may run different versions, and a value inserted into the enumeration would shift every number
behind it. A word the receiver does not know becomes UnknownError. "No room" is always sent
and read as RemoteStorageFull - it is the other computer's drive that is full, and the user
must not go looking on this one.

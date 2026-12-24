# PeerProtocolTests

Module comment for PeerProtocolTests.cpp.

## line

Puts the name into a line the way the link does (PeerProtocol.md#json-output) and reads it
back with the parser of the other end. A line break inside the line would end the message
early, so the line must not hold one.

## names

File names may hold quotes, backslashes, line breaks and control characters; whatever the
name, the other computer must read exactly the name that was sent. Bytes above 0x7f pass
unchanged, so a UTF-8 name is among them.

## escapes

The exact spelling of the escapes, since a computer running another version reads them with
its own parser.

## reasons

Every reason that has a word (PeerProtocol.md#reasons) is read back as the reason it was
sent for.

## no-space

A full drive is sent as "no_space" whichever of the two reasons the sender had, and read as
RemoteStorageFull: it is the other computer's drive.

## unknown

A reason without a word goes out as "failed"; that and a word this version does not know
are read as UnknownError rather than as some other reason.

## refusal

One line ending in a line break, with the message intact although it holds quotes and a
line break of its own.

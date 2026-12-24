# ComputerLinkTests

Module comment for ComputerLinkTests.cpp.

## ComputerLinkTest

Two computers in one process: the DeviceLink with its identity in "server" is the computer
that shows the code and serves files; PeerClient with its identity in "client" is the one
that types the code and synchronises. Both register the other in the one configuration, which
is why every test ends by removing two devices. Searches go to loopback and to the discovery
port the link really bound. Synchronize::start() clears the stop flag the transfer loops ask.

## code

The code is eight characters from the first forty bits of the token, and what a person types
- lower case, a blank, the hyphen - is read as the same code.

## proof

The proof changes with the code, the role and either certificate, and an empty code proves
nothing.

## pair

Typing the code pairs both computers with each other; a wrong code is refused and five of
them close the pairing; without an open pairing the search finds nobody and a direct request
is told so; a computer given its own code says so and registers nothing.

## config

A paired computer yields an account marked as a computer that CloudStore takes.

## files

The seven operations against real files on the other side, including the time of the
original, which the protocol carries in whole seconds, and the part file that must be gone.

## refusals

A missing directory does not list as empty, a move does not replace, a directory with content
stays, and paths that are relative or climb are refused - and the connection is still usable
afterwards.

## links

Only the link to a file is listed; the link to a directory and the dangling one are not.

## sync

A tree goes to the computer and comes back from it through the engine, and a second pass in
either direction copies nothing.

## two-way

A two-way item settles, and a deletion on either side arrives on the other - the engine's
recorded state works with this place as with any other.

## generations

The replaced version is kept beside the new one on the other computer, which needs the move
there to work and to refuse nothing it should not.

## search

With a wrong port stored, the computer is found by its fingerprint.

## firewall

The other computer is played by a socket that sends its answer only to the port named in the
question, as it arrives when a firewall drops the answer to the searching socket; the pairing
must still succeed (DeviceLink.md#reply-port). Answers nobody waits for - no open pairing, no
paired computer with that fingerprint - are not kept (DeviceLink.md#relayed-answers).

## trust

Another certificate than the one stored is not trusted, and a computer that was unpaired on
the serving side is refused on the open connection and on a new one.

## away

A stopped link is unreachable; once it is back the computer is used again.

## local-failures

A download whose local directory is missing and an upload of a file that is gone fail on
this side, while the other computer is in the middle of an answer or waits for a request.
The connection of the first is dropped, not handed back half read (PeerClient.md#download);
both leave nothing behind on either computer, and the next transfer works.

## home

The home directory the other computer names at the greeting is where the directory dialog
starts (PeerClient.md#home); it has to be a path that computer serves. The dialog asks through
SshDirInspector, which for a computer takes the home from the greeting
(SshDirInspector.md#computer-home), lists a directory there and reports a missing one.

## permissions

A directory of the serving computer that may be read but not written, with one file that may
not be read, and then the directory closed altogether. Creating, uploading, moving, removing,
downloading, listing and asking each come back as PermissionDenied - the user is told what is
wrong instead of "unknown error" - and nothing is changed. Not as root, who is refused
nothing, and not on Windows, whose permissions do not work this way.

## no-ranges

The protocol between two computers sends a file as a whole. An account of that kind says so
(CloudStore.md#ranges), and a caller that asks for a part anyway gets RangeIgnored, the same
answer as from a server that ignores the range, and falls back to the whole file; nothing is
written into the local file.

## named-address

The user may type the address the other computer shows, "host:port" in one piece
(PeerClient.md#pair_with). Then exactly that place is asked: where nobody listens the result
is NotFound although a pairing is open a port further, and a port in the address goes before
the one of the separate field.

## pair-again

Two computers that already know each other are paired once more, as after one of them was
set up anew. The known computer is renewed and answers as before.

## entry-names

A file on the other computer whose name holds a backslash - an ordinary name there, a
separator on Windows. Such an entry is left out of the list (WebDav.md#entry-names): its
name would lead out of the folder on the side that reads it.

## stopped

The transfer limit makes the files last far longer than the test waits before it stops the
pass. Download and upload both end as Stopped, which is no error. The other computer
publishes nothing of the half upload (PeerServer.md#put), and the next request is answered
as usual.

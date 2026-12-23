# PeerChannel

Module comment for the module `afs_core.peer_channel` (PeerChannel.cppm / PeerChannel.cpp).

## PeerChannel

One TLS connection between two paired computers, for both ends: the client connects with it
(PeerClient.md), DeviceLink wraps an accepted connection in it for a file session
(DeviceLink.md#files). It carries what the file protocol is made of - text lines and framed
blocks of bytes - and owns the socket and the TLS session until it is destroyed. Reading is
buffered, because a line and the frames that follow it may arrive in one record.

## connect

Resolves the name (IPv4 only, like the rest of the link, DevicePairing.md#local_ipv4_addresses),
connects with a limit of five seconds and then works with thirty second timeouts. The limit is
short on purpose: a computer that is switched off answers nothing at all, and the system's own
timeout of a minute or more would be paid by every pass that finds it away. Failure is an
SshUnreachable, so the synchronisation treats the computer like a server that is not there.

## tls

TLS 1.3 with this computer's own certificate (DeviceIdentity.md), so the other side can
recognise it. The certificate of the other side is not verified by OpenSSL - it is self-signed
and no authority exists - but handed out as a fingerprint, and every caller compares it: with
the fingerprint stored at pairing (PeerClient.md#trust) or inside the pairing proof
(DevicePairing.md#pairing_proof).

## no-delay

The protocol is request and answer in small lines. Without TCP_NODELAY each one waits for the
acknowledgement of the one before, which costs forty milliseconds per file on some systems.

## frames

The content of a file travels as blocks, each behind four bytes with its length (big endian,
at most FRAME_LIMIT). Length zero ends the file, 0xffffffff ends it as abandoned: the sender
could not go on reading, or the user stopped the pass. Blocks instead of one announced size,
because a file may grow or shrink while it is read, and the receiver must be able to tell a
complete file from one that broke off without closing the connection. `big_endian` turns a
length into the order of the wire and back: the same swap on a little endian machine, nothing
on a big endian one.

## wait_readable

True when a read would not block for long: bytes are buffered here or in OpenSSL, or the
socket has some - or was closed, which the read that follows then reports. The server waits
with it in short steps so that it can look at its stop condition in between.

## interrupt

Shuts the socket down from another thread, which makes a blocked read or write on the
channel's own thread return at once. DeviceLink ends its file sessions with it when it stops.

## broken-pipes

Writing to a connection the other side has already closed raises SIGPIPE on Unix, and the
default action ends the program - a computer that goes to sleep in the middle of a transfer
would take AutoFileSync with it. OpenSSL writes through write() and cannot pass MSG_NOSIGNAL,
so the signal is ignored for the process once a link or a channel is opened; the write then
fails with an error like any other. Windows has no such signal.

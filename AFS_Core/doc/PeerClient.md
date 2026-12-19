# PeerClient

Module comment for the module `afs_core.peer_client` (PeerClient.cppm / PeerClient.cpp).

## peer

A paired computer as a place to synchronise with: the same seven functions every cloud
provider has (CloudStore.md#cloud_store), spoken over the link's own TLS port to the
DeviceLink of the other computer (DeviceLink.md#files). No SSH server, no share and no
account is needed there - which is the point of pairing two computers. This module also
holds the client's half of the pairing (pair_with).

## identity

The certificate this computer shows is the one its own DeviceLink serves with
(DeviceIdentity.md), read from the same directory, so the other computer sees one identity
whichever of the two connects. Tests name another directory: both ends live in one process
there and must still be two computers.

## addresses

Where a computer is reachable changes - the router hands out a new address, the link had to
take another port. Tried in this order: the address the computer was last reached at or last
called from (note_address, kept in memory), the address stored at pairing, and finally a
search by fingerprint over UDP (DeviceLink.md#discovery), which only the computer with that
certificate answers. What worked is remembered for the next connection. The configuration is
not updated: it would be marked changed by every move in the network.

## away

A computer that is off is found out by a connection attempt and a search, a second or two in
all. The engine asks for many files in a pass, so the failure is remembered for RETRY_AFTER
and answered at once meanwhile. A call from that computer (note_address) clears it.

## Search

The port and the addresses a search is sent to: by default the link's port on the broadcast
address of every network this computer is in (DevicePairing.md#local_ipv4_broadcasts). Tests
send to loopback and to the port their link really bound. A search waits SEARCH_TIME for the
first answer and only a moment for further ones.

## relayed-answers

The question names the port of this computer's link (DeviceLink.md#reply-port), and the
search takes answers from two places: its own socket, and what the link received at that port
since the search began (DeviceLink.md#relayed-answers), looked at every RELAY_POLL_TIME. With
a firewall on this computer only the second way delivers anything. An answer that comes both
ways counts once.

## trust

The other computer must show exactly the certificate it paired with; anything else is
ServerNotTrusted and nothing is sent. A computer that shows the right certificate but answers
the request for a file session with anything but its greeting has unpaired this one - that
is reported as such, since trying again cannot help.

## Session

A connection that has been greeted, borrowed from the pool or opened for the caller, and
given back when the caller is done - unless it broke or was left in the middle of a file.

## pool

Opening a connection costs a TLS handshake; a pass asks for thousands of files. Up to
IDLE_CHANNELS greeted connections per computer wait for the next request. forget() drops
them, the remembered address and the "away" mark - when a computer is unpaired or paired
anew.

## Broken

Thrown when the connection itself failed, as opposed to the computer refusing a request
(RemoteFailure). The difference decides what happens next (see retry).

## retry

A connection from the pool may have been closed by the other side since it was last used -
idle for too long, the program restarted. A request that fails on such a connection is
repeated once on a new one. A request that fails on a new connection is reported as a lost
connection: repeating it again would only repeat the failure.

## refusals

An answer with `ok` false becomes a RemoteFailure with the reason the other computer named
(PeerProtocol.md#reasons); the engine reports it like the refusal of any server.

## list

A line that does not parse or names something that is not a plain entry name
(FilesystemUtil.md#plain_entry_name) is logged and skipped. The names come from another
computer and are used to build paths on this one.

## download

Writes the frames to the local file and gives it the time of the original. A stop request or
a local write error leaves the rest of the file unread, so the connection is not returned to
the pool. Progress and the transfer limit are handled per block, as in the SFTP loops
(TransferLimit.md#pace).

## upload

Announces path, size and time, waits for the go-ahead and sends the frames. A stop request
ends the stream as abandoned and reads the answer, so the connection stays usable and the
other computer removes its part file (PeerServer.md#put).

## home

The home directory the other computer named in its greeting, for the folder dialog.

## find_pairing_computers

Asks the network who is showing a pairing code right now (DeviceLink.md#pairing-discovery)
and returns address, port and name of everyone who answers, each once.

## pair_with

The client's half of the pairing: finds the computer that shows a code - or goes to the
address the user typed, "host" or "host:port" - and proves that it knows the code without
sending it (DevicePairing.md#pairing_proof). The answer must carry the other side's proof;
without it somebody else answered, and that is treated as a wrong code. A computer that meets
its own certificate has been given its own code. On success the other computer is stored as a
device with the address it was reached at.

## own-answer

This computer shows a code too while it searches, so its own link answers the search, once
per network interface. Being told "same computer" by one of the answers therefore says
nothing while another computer answered as well: the result of the other one counts, and
"same computer" is reported only when nobody else had anything to say.

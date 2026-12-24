# DeviceTests

Module comment for DeviceTests.cpp.

## DeviceLinkTest

Every test gets a directory of its own for the PC's identity, the phones' identities and the
log, and starts the link on port 0 so that two test processes - or a test and the user's
program - never meet on 52381. The link is a singleton; TearDown stops it and removes the one
device the tests register, so the configuration in memory is as before.

## identity

The identity must survive a restart and be private: a regenerated certificate would unpair
every phone, and the key is as sensitive as an SSH key.

## token

The token's whole purpose is to be worth nothing after one use or after a few wrong guesses.

## qr

The QR content is parsed by the app, so its exact shape is pinned here: a change on this side
must be a conscious one on both sides.

## pair

The end-to-end path of a pairing with a real TLS client: the device lands in the configuration
with the fingerprint from the handshake, the dialog gets it from take_paired once, and the
phone saw the certificate the QR code promised. A name with a line break is a bad request
(Device.md#valid_device_name): it would otherwise split the pairing.done file into lines the
other process reads as fingerprint and host key.

## hello

A hello is accepted by certificate, not by id: a second phone with the first one's id is a
stranger.

## repair

A reinstalled app pairs again under its old id; the entry is replaced, not duplicated, and the
new certificate is the one that counts from then on.

## config

Devices round-trip through the configuration file with every field, as the SSH accounts do.

## serve

The serve flow end to end against the local sshd, which stands in for the phone's SFTP
server: the device's item names a local directory as "<id>:/path", the hello carries the
test account and serving, and the reply must run items, serve, done, with the files copied
to the PC side and the live account and the run gone afterwards. A hello without serving or
without items ends in idle. The host key the phone sent at pairing is pinned
(SshHostKeyVerification.md#verify_pinned_host_key): with a wrong key nothing is copied.

## local-sshd-key

Read with libssh itself rather than from /etc/ssh, so the test pins the key type the client
actually negotiates with this server.

## shared-files

A second DevicePairing on the same directory stands in for the other process: the token it
opens is the link's token, the pairing result lands in pairing.done and is taken once, and the
port file appears with the link and goes with it (DeviceLink.md#shared-files). A stale port
file left by a crashed process loses against the port this process actually listens on.

## discovery

The discovery socket answers its own fingerprint with the TCP port and ignores every other
one (DeviceLink.md#discovery), checked over loopback on an ephemeral port.

## part-files

A copy to a phone account (pinned host key, live account pointing at the local sshd) replaces
an existing file completely and leaves no part file behind; a leftover part file is excluded
from every synchronisation (SyncFileSsh.md#part-files).

## pairing-ended

Closing the pairing dialog ends the pairing: the token file goes, and the token no longer
pairs anything although it has not expired. Ending a pairing that has no directory is
harmless.

## broadcasts

Which networks the test machine has is not known, so only what always holds is checked
(DevicePairing.md#local_ipv4_broadcasts): the limited broadcast comes first, every entry is
an IPv4 address and the loopback network is not among them.

## hosted-elsewhere

Program and background service share one link: the process that does not listen reads what
the other one wrote (DeviceLink.md#shared-files). The link of the test is started and
stopped so that it knows its directory without hosting, then the files of a hosting process
are laid there: its port answers for the offer and for where the link is reached, and the
presence of a phone is found in the list, past a damaged line and the line of another
device. The result of a pairing done in the other process carries, for a computer, its
address and port; a result whose id is not one is not taken.

## directions

The phone shows each item with an arrow. Its direction comes from the side the device stands
on: the target makes it "toPhone", a two-way item "both". A switched-off item is listed as
such, and an item between two local folders belongs to no device (DeviceLink.md#items).

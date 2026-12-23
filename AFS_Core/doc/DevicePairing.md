# DevicePairing

Module comment for the module `afs_core.device_pairing` (DevicePairing.cppm / DevicePairing.cpp).

## DevicePairing

The one-time token that proves a phone has seen the QR code on the PC's screen. One token at a
time: a new begin() replaces the old one, which the pairing dialog does whenever it opens, so a
code photographed earlier is worthless once the dialog has been closed.

## begin

Sixteen random bytes as hex and a ten minute deadline, written to the token file. The deadline
is wall-clock time, because the file is read by another process (the background service may
host the link); a clock change on the PC can therefore stretch or cut the window, which is
harmless for ten minutes.

## files

The token lives in `pairing.token` in the configuration directory, owner-only from creation
(FilesystemUtil.md#private-files) and replaced atomically, so the GUI can open a pairing that the background service redeems
(DeviceLink.md#shared-files). The failure count stays in the memory of the redeeming process.

## redeem

Consumes the token on the first match by deleting the file. A wrong token counts as a failure; after FAILURE_LIMIT
of them the token is dropped altogether, so that guessing it over the network - 128 bits, but
still - gets five tries and then needs the user to open the dialog again.

## FAILURE_LIMIT

Five: enough for a phone that resends after a dropped connection, far too few for an attacker.

## PairingOffer

Everything the phone needs to find and trust the PC, assembled by DeviceLink.md#offer: the
addresses and port to connect to, the certificate fingerprint to pin and the token to present.

## qr_content

An https URL to the project's site with the offer in the fragment. A fragment is never sent to
the server, so the token and fingerprint stay between the two devices even when a plain camera
app opens the link; the site shows the app's install links to a phone without the app, and
Android hands the link to the app once it is installed (an app link on the /pair path). The
name is percent-encoded because it is the one free-text field; the rest is hex and digits.
The expiry `e` is the PC's wall-clock deadline (see begin) and only the PC judges it: the
phone's clock may be hours off (a dual-boot PC whose hardware clock runs on UTC is an hour or
two behind under Windows), and an expired token is refused as pairing_closed anyway
(DeviceLink.md#protocol), which the app reports with the same advice. The field stays in the
code for app versions up to 0.1.0, which compared it with their own clock.

## local_ipv4_addresses

Every IPv4 address of an interface that is running and not loopback, in the order the system
lists them; the phone tries them one after the other, with a few seconds per address, so an
address that leads nowhere costs the user a wait. "Running" rather than "up": a docker or
libvirt bridge without a client is administratively up but has no carrier. IPv6 is left out of the first version: a home
network reaches the PC over IPv4, and link-local IPv6 addresses need a scope the phone cannot
know. Written for Windows against the documented API without a compiler at hand, like the
watcher backends (ChangeWatcher.md#Backend).

## random_hex

Empty when the random generator fails: the buffer would hold zeros, and a token of zeros is one
anybody can guess. Without a token no pairing is opened.

## redeem_if

redeem() for a caller that cannot present the token itself: the predicate is shown the token
and says whether the request proves knowledge of it (DeviceLink.md#pair-computer). Failures
count against the same limit.

## pairing_code

What a person types from one computer's screen into the other: eight characters made from the
first forty bits of the token, from an alphabet without I, O, 0 and 1, which look alike.
Eight characters are short enough to read across a desk; forty bits are enough because the
code is never sent, an attacker gets five tries (FAILURE_LIMIT) and ten minutes, and the proof
makes guessing offline slow (pairing_proof). The phone still gets the whole token through the
QR code. A token whose first ten characters are not all hexadecimal digits has no code, like
one that is too short: read as far as it goes it would give every such token the same code.

## normalized_code

The code as typed, without the hyphen, blanks or a line break, in capitals - so that
"k7qf 2mxp" is the code the dialog shows as K7QF-2MXP.

## pairing_proof

PBKDF2-HMAC-SHA256 over the code, salted with the role and the fingerprints of both
certificates of the TLS connection the proof travels on. The client sends its proof; the
server answers with its own. Neither reveals the code, and a man in the middle gains nothing:
he terminates TLS with a certificate of his own, so the proof he receives is bound to a
fingerprint the real server does not see, and he cannot make a valid one without the code.
The many iterations turn the forty bits into years of computing for anyone who tries to find
the code from a proof he overheard within the ten minutes it is worth anything. The role in
the salt keeps the server's proof from being the client's sent back.

## local_ipv4_broadcasts

The broadcast address of every running IPv4 network of this computer, and the limited
broadcast 255.255.255.255 first. The limited one leaves through one interface only on most
systems; a computer with cable and wireless reaches the other network through the directed
address. Written for Windows against the documented API without a compiler at hand, like
local_ipv4_addresses.

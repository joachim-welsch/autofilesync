# PairComputerDialog

Module comment for PairComputerDialog.h / PairComputerDialog.cpp.

## PairComputerDialog

Pairs this computer with another one. The dialog is the same on both: each shows its own code
and takes the code of the other, and typing either one into the other pairs them - the user
need not know which computer is "server" and which "client", and cannot open the wrong half.

## own-code

The code in large type, readable from the other desk, and below it the name, addresses and
port of this computer for the case that the search does not find it (see address).

## other-code

The field for the other computer's code has the focus and Connect is the default button, so
typing eight characters and pressing Enter is the whole interaction.

## address

Empty in the normal case; its hint says so. It is for networks that do not pass the search -
some guest networks, a VPN - and takes what the other dialog shows: the address, optionally
with ":port".

## show_offer

Starts the link if necessary and shows the code of the current token, or a fresh one when the
old one ran out or was closed by wrong attempts, as PairDeviceDialog does
(PairDeviceDialog.md#renewed-code).

## connect

Checks that eight characters were typed before anything is sent - a wrong code costs one of
the other computer's five attempts. The pairing itself takes a second or two and runs in the
dialog's thread behind a busy cursor.

## results

What went wrong, in terms of what the user can do: nobody found (is the dialog open there,
same network, else the address), wrong code, no code shown there, the code typed was this
computer's own.

## paired

Either side may complete the pairing: the timer notices when the other computer typed this
one's code (DeviceLink.md#take_paired), the Connect button when this one typed the other's.
The fields are disabled afterwards; the caller reads paired().

## trust

Says what pairing grants - each computer can read and write the other's files with the
rights of the user there - before the user grants it.

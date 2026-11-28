# PairComputerTest

Module comment for PairComputerTest.cpp.

## PairComputerTest

The dialog and what follows from a pairing, with the "other computer" played by PeerClient
under an identity of its own in the sandbox. Every test removes the paired computers, the
connections and that identity again.

## other-computer

Both ends of a pairing live in the test process and write into one configuration, so a
pairing leaves two computers in the list: the one the program sees and the program itself as
the other one sees it. pair_other_computer() pairs without the dialog for the tests that are
about what comes after.

## pairing

The dialog shows the code the link accepts; when the other computer types it the dialog
reports the pairing, and the program offers to set up a synchronisation.

## no-port-without-computer

Closing the dialog without a pairing closes the port again.

## mistakes

Three characters are not a code, and the program's own code is recognised as such without
being spent.

## status_of

The status line is wrapped to the width of the dialog; the line breaks are taken out before
it is compared with the text.

## devices

The list of devices names the computer as one and unpairs it after asking.

## folders

The folder dialog lists the folders of the other computer and its home button leads to the
home directory there.

## sync

"Synchronise once" copies a file to the other computer through the program's own link.

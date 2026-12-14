# SyncItemDialog

Module comment for SyncItemDialog.h / SyncItemDialog.cpp.

## pages

One tab per question a user asks, instead of one "options" tab with everything on it:

- Allgemein - what and where to: name, "active", type, source and target (#place-boxes).
  Someone who fills in only this tab has a working item.
- Art - how: the kind of synchronisation with its options (#mode). It has a tab of its own
  because with it the first tab showed some twenty controls at once, and that many put a
  new user off before they have typed a name.
- Auswahl - which files: exclusion patterns, the size limit (#size-filter), empty files and
  symbolic links (#symlink-mode).
- Schutz - how safely it lies in the target: earlier versions (#generations-limit), encryption
  (#encrypt-target) and the proof of backup.
- Zeitplan - when: immediate watching, the pause between runs (#pause), the warning about an
  unreachable side and the time window (#schedule).
- Erweitert - when a file counts as changed: the comparison criteria (#options-grouped).

The fields of the first tab start at the top; the dialog is as high as its highest tab, and
fields pushed to the bottom left a blank area that looked like a fault. No tab holds more than
about eight lines, so the dialog is less than half as high as it was with the options tab.

## label-column

The labels of name and type on the first tab stand in a grid column as wide as the longest label, so no label
touches its field whatever the language. Before, the column was a fixed 60 pixels.

## place-boxes

Source and target each have a frame with their name as its title. The path field takes the
whole width of the dialog, because the path is what the user has to check and a long one must
be readable without scrolling inside the field; beside four or five buttons it got less than
half the width, and the target less than the source. The buttons that fill the field stand in
a row below it, inside the same frame, so it is plain which path a button belongs to.

## mode

"Quelle nach dem Kopieren löschen" and "Zwei-Wege-Synchronisation" were two check boxes that
locked each other; with "neither" that makes three kinds of synchronisation, and three radio
buttons say so: back up (source to target, the source stays), reconcile in both directions,
and move. The configuration still stores the two flags (SyncItem.md); a stored item with both
is shown as a move, which is how the old locks resolved it.

Below the three buttons stand only the options that mean something for the chosen kind; the
others are hidden, not greyed out, so nobody has to work out why a box cannot be ticked:

- back up: "Gelöschte Dateien im Ziel ebenfalls löschen", "Kopieren, auch wenn Zieldatei neuer
  ist", "Umbenennen und Verschieben erkennen";
- reconcile: "Gelöschte Dateien im Ziel ebenfalls löschen", "Bei Konflikten beide Fassungen
  behalten" and the hint (#two-way-hint);
- move: none.

The options share one block instead of standing under their own button, because "Gelöschte
Dateien im Ziel ebenfalls löschen" belongs to two kinds and a check box can stand in one place
only. An option that the chosen kind does not have is cleared - except the conflict copies
(#conflict-copies-two-way-only) - so the configuration never stores a pair the core would have
to sort out (#option-locks). The dialog
is fitted while all of them are shown; switching the kind then only re-lays the page and the
dialog keeps its size.

## mode-locks

Two settings on other tabs rule out a kind of synchronisation: an encrypted target cannot be
reconciled (#encrypt-target), and "follow the link" works for a backup only (#symlink-mode).
The radio buttons concerned are disabled, and because the reason stands on another tab, a line
under them names it and the tab. The other way round, reconciling disables "Ziel
verschlüsseln" with a line beside it, and "follow the link" is not offered at all outside a
backup. The lock always shows where the user is about to click; nothing is changed behind
their back on a tab they are not looking at.

## pause

The label names what the number is - the pause between two runs - and the unit follows the
field. "Sekunden Pause:" in front of a bare number read like a setting that is on or off.

## options-grouped

The three comparison criteria form a group of their own with a frame and a title, on a tab of
their own: they answer a question few users ask, and their defaults are right for nearly
everyone.

## tolerance-beside-time

The tolerance of the time comparison stands inside the criteria group, indented right below the
date criterion it qualifies, and is enabled only while that criterion is checked: it has no meaning
without it, and greying it out says so without a hint text. The range reaches 3600 s because
FAT stores local time and a DST change shifts every stored time by an hour; the default of two
seconds is the coarsest step a common file system keeps (see FileDifference.md#time-tolerance).

## option-locks

Options that make no sense together lock each other, and the whole set is re-evaluated from
the current state after every click, so no click can leave a stale lock behind:

- A move would have "Gelöschte Dateien im Ziel ebenfalls löschen" delete the moved files in
  the target on the next pass, because the source no longer has them; a move does not have
  the option (#mode).
- Two-way sync and "Kopieren wenn Ziel neuer" contradict each other (the newer side wins
  versus the source always wins), so the option belongs to the backup alone as well.
- "Kopieren wenn Ziel neuer" needs a criterion that can find a newer target at all: only the
  time and the size comparison report DestModified in a one-way sync.
- The type Datei has no target-only files, so "Gelöschte Dateien im Ziel" is locked there.

A locked option is cleared as well, so the configuration never stores a forbidden pair - that
also resolves an old file that has both options set. The tolerance field follows the time criterion for the same reason
(#tolerance-beside-time).

## exclusions-one-per-line

One wildcard pattern per line; blank/whitespace-only lines are ignored so trailing newlines or
accidental extra Enters don't turn into a pattern that matches nothing (or, worse, an empty
pattern).

## empty-wildcard-allowed

An empty wildcard is a valid, meaningful choice (matches every file - see
SyncBase::syncDirEntry()'s "wildcard.empty() || wildmatch(...)"), not an incomplete form;
requiring one just blocked OK with no indication why.

## no-volume-spec-on-unix

No volume spec on Unix: mountpoints already identify drives, and a "path (device)" suffix would
not be a valid path - nothing downstream (pathContainsVolumeName expects the "Label (C:)rest"
form) understands it.

## name-compared-against-original

name_ is the original name (set in set_data(), still unchanged here since
TransferDataFromWindow() only runs after Validate() succeeds). Comparing against it - not just
checking name_.empty() - also catches renaming an existing item onto another item's name, not
just brand-new items.

## track-moves-implied

A two-way item keeps a sync state anyway and recognises renames with it
(SyncFile.md#renames), so the option is stored as set for a two-way item and offered for the
backup only (#mode). The check box itself is left alone while it is hidden: someone who tries
two-way sync and goes back to the backup finds it as they left it. It is the one-way item's
choice (SyncItem.md#track_moves_). A file item has nothing to rename,
so there the option is locked too.

## two-way-hint

Two-way synchronisation now carries deletions and renames across, which is more than the
option's name says and the one thing a user must not be surprised by. A line under the options
says so while that kind is chosen, and hides when it is not, so the page stays short for
everyone else. The text is wrapped to a fixed width in device-independent pixels,
since a wxStaticText does not wrap by itself and the sizer would widen the dialog to the
sentence instead.

## conflict-copies-two-way-only

"Bei Konflikten beide Fassungen behalten" (SyncItem.md#conflict_copies_) only means something
when both sides may change, so it is shown under two-way sync and hidden without it (#mode).
Its value is left alone while it is hidden: a user who switches two-way sync off and on again
finds the option as they had it.

## phone-buttons

"Handy…" next to "SSH…" on both sides: a paired phone is a place like an SSH server, but the
user should not have to know that, so it gets its own button and its own dialog
(PhoneDirDialog.md). Without a paired phone the button explains where to pair one instead of
opening an empty dialog.

## cloud-button

"Cloud…" beside the target offers the folders that the sync clients of cloud providers keep on
this computer (CloudFolders.md#cloud_folders). Someone without a NAS or an SSH server still has
a cloud account, and without the button they would have to know where the client hides its
folder. With one folder found the list is skipped; with none a message names what to install.
The choice opens the ordinary directory dialog inside that folder instead of filling the field
right away: a backup rarely belongs in the top level of a cloud folder, and the top level of
Google Drive cannot be written to at all, only "My Drive" below it. The button stands at the
target only. A cloud folder as the source can hold files that exist only online, and reading
them would download the whole cloud; whoever wants that can still pick the folder by hand.

## symlink-mode

How the item treats symbolic links (SyncItem.md#symlink_mode_): a choice of the three modes on
the selection page, with the default first, and under it one line that says what the chosen mode
costs - that a target without links skips them, or that following a link may copy far more
than the folder that was chosen. The default needs no line, so none is shown for it.

The locks: with the type "file" there is nothing to choose, because the file the item names is
always followed; the choice falls back to the default and is disabled. "Follow the link" locks
reconciling and moving (#mode-locks), since the core does not follow links for such an item
(SyncBase.md#follows_links), and while one of those two is chosen the entry is taken out of
the list. A stored item that has both anyway is shown with the default mode, which is how the
core runs it.

## generations-limit

The number of earlier versions to keep stands indented right below "Ältere Fassungen
aufbewahren (Generationenprinzip)" and is
enabled only while that option is checked, like the tolerance below the time criterion
(#tolerance-beside-time). 0 means all, which the label says, because a spin control cannot
show a word. The upper bound of 999 is far beyond any sensible use and keeps the field narrow.

## encrypt-target

"Ziel verschlüsseln" locks what an encrypted target cannot do (TargetEncryption.md#refusal):
two-way synchronisation and move tracking are cleared and disabled, and the comparison is set
to time and size and locked, because that is what is compared whatever is ticked
(FileDifference.md#encrypted-target) - the dialog shows what will happen. Two-way in turn
disables the option (#mode-locks). A hint below the option says in two sentences what encryption means.
Ticking it without a key opens the key dialog (EncryptionKeyDialog.md); if that is cancelled
the tick is taken back, so no item is saved encrypted for a key nobody has seen. A source on
a server is refused at OK with a message, since the source field may change after the tick.

## schedule

The schedule (Schedule.md) shares its tab with the other settings about when a run happens
(#pages). Hours and minutes are spin controls that wrap around, the days seven
check boxes in the order of the week; all are greyed out while "Nur zu bestimmten Zeiten" is
off. A hint says what the schedule does not hold back and how a window across midnight counts,
the two things a user cannot guess.

## size-filter

The size limit stands on the selection tab below the patterns, because both answer the same
question - what this synchronisation leaves out. 0 means no limit, which the label says.

## computer-buttons

"Rechner…" beside source and target opens the folders of a paired computer in the dialog
that browses servers (SshDirDialog.md#computer). With one computer paired nothing is asked;
with several the user picks one, unless the field already names one. Without any the message
says where to pair one.

## computer-start

The dialog opens in the folder the field already names, otherwise in the user's home
directory on the other computer - the place where the folders are that somebody wants to
synchronise - and at the root only when the computer cannot be asked.

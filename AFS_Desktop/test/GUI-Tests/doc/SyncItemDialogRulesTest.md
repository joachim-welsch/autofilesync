# SyncItemDialogRulesTest

Module comment for SyncItemDialogRulesTest.cpp.

## inspect_and_cancel

These tests are about the dialog's own rules, not about creating anything: the action reads
and pokes the controls and always cancels, so the configuration is untouched and the fixture's
TearDown has nothing to find.

## ok_enabled

OK is guarded by EVT_UPDATE_UI, which only runs while the event loop is idle; the pump before
reading the state is what lets the rule catch up with the last keystroke.

## option-locks

Options lock each other (SyncItemDialog.md#option-locks): "Kopieren wenn Ziel neuer" is locked
without a time or size criterion; the type Datei locks "Gelöschte Dateien im Ziel löschen".
Every lock is tested in both directions - locking and releasing - because a lock that never
releases is a bug the user cannot work around, and where a lock clears the option, the cleared
value is checked too.

## mode

The kind of synchronisation is one of three radio buttons (SyncItemDialog.md#mode), and each
shows only its own options. Reconciling hides and clears "Kopieren wenn Ziel neuer", a move
hides and clears "Gelöschte Dateien im Ziel löschen", and coming back shows them again,
unticked. One test
checks that the three buttons really form one group, because they stand between check boxes.

## exclusions-round-trip

The saving direction is covered by SyncOptionsTest; this test opens the edit dialog for an
item that already has exclusions and reads them back from the text box, one per line. The
item goes straight into the configuration: the round trip through the dialog is what is
under test, not the creation.

## two-way-implies-moves

Two-way sync hides "Umbenennen und Verschieben erkennen" and shows the hint line under its own
option (SyncItemDialog.md#track-moves-implied, #two-way-hint); going back to the backup shows
the option, as it was left, and hides the hint again. That a two-way item is stored with the
option set is covered by SyncOptionsTest. The type Datei locks the option on its own, since a file
item has nothing to rename.

## conflict-copies

"Bei Konflikten beide Fassungen behalten" is ticked by default and shown only with two-way
sync (SyncItemDialog.md#conflict-copies-two-way-only); hiding it keeps its value.

## watch-changes

"Änderungen sofort übernehmen" is ticked for a new item (SyncItem.md#watch_changes_) and
never locked: a side over SSH is simply not watched, the help says so.

## symlink-mode

SyncItemDialog.md#symlink-mode. A new item treats links as before; with the type "file" the
choice is locked and falls back to the default, since the named file is always followed. The
hint appears only for a mode that needs one. "Follow the link" locks two-way sync and moving
and says why under the radio buttons (SyncItemDialog.md#mode-locks); choosing another mode
frees them again. Two-way sync and moving in turn do not offer "follow the link" at all.

## generations-limit

The limit on earlier versions is 0 and locked in a new item, opens with the generations option
and refuses more than 999 (SyncItemDialog.md#generations-limit). An item stored with a limit
shows it when edited, and a changed value reaches the configuration with OK.

## schedule

On the schedule tab the times and days are locked without the tick; with it a new schedule
covers all days, and a window, with one day taken out, reaches the configuration with OK
(SyncItemDialog.md#schedule).

## size-filter

The limit on the selection tab is 0 for an item without one, and a value entered reaches the
configuration with OK.

## templates

Each template gives the settings of its case (SyncTemplateDialog.md#templates) and a name of
its own, and refuses one folder for both sides. Through the menu, choosing "Spiegeln" and two
folders adds that item to the configuration and to the list.

# RestoreTreeDialog

Module comment for RestoreTreeDialog.h / RestoreTreeDialog.cpp.

## RestoreTreeDialog

"Bring my encrypted backup back": the encrypted folder, a folder to restore into, one option
and a button (RestoreTree.md). It is separate from RestoreDialog, which lists single deleted
files and versions; here nothing is listed and the whole folder comes back.

## encrypted-targets

The targets of the synchronisations that encrypt are offered in the list, the first one
chosen, since that is nearly always the folder meant. Another folder can be typed, picked on
a drive or picked on a server.

## on_choose_server

Account first, then the folder on it, as in the synchronisation dialog; the result is written
the way an item's target is ("account:/path").

## worker

The restoring runs on a thread of its own so the window stays responsive and can stop it.
Progress and result reach the window through CallAfter. The thread is the last member, so
destroying the dialog first asks it to stop and joins it; the destructor only notes that the
window is closing, so nothing is posted any more, and wxWidgets drops what was already queued
for the destroyed window. Starting again replaces the thread, which joins the one that ended.

## close-while-running

While files are being restored the close button reads "Abbrechen" and only asks the worker to
stop; the dialog stays until the result is shown, so the user sees how far it got.

## show_result

One line with the three numbers that matter - restored, already there, failed - and, if
anything failed, a box listing the first failures by file. A refusal is shown in the same line.

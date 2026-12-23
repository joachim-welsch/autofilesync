# MainWindow

Module comment for MainWindow.h / MainWindow.cpp.

## on_update_sync_item_selected

DeleteSync requires a sync item to be selected; EditSync requires exactly one (several-selected).

## report_background_service

Shared by both background service commands: report success in the status bar, failures in a
dialog because they need the user to react.

## chat_dialog_

Kept alive once created: the chat is hidden rather than destroyed on close, so the conversation
survives until the program ends.

## autostart-toolbar-state

on_start_continuous_sync() (the manual "Start" handler) always pairs this mode switch with
toolbar_.set_started(true); this auto-start path used to skip it, leaving the toolbar showing
"Start" while a sync was already running in the background.

## enable_autostart

Writes the .desktop file that starts the program at login.

## disable_autostart

Removes the .desktop file again.

## apply_proposal

Dispatches the assistant's proposal (SyncProposal.md#Proposal): a new item goes through
add_sync_item_from, a deletion through delete_sync_item with the item looked up by name, so a name
the model got wrong ends in the same "not found" message as a delete without a selection.

## delete_sync_item

The delete command's confirmation and removal, shared by the toolbar/menu (the selected item)
and the assistant (an item by name): one question, one autosave path, whichever way it starts.

## add_sync_item_from

The assistant's proposal (see SyncProposal.md) enters the configuration through the same dialog
and the same save_data()/add()/autosave path as a hand-made item, prefilled instead of empty:
nothing the chat suggests is written before the user has seen it in the dialog and pressed OK.

## save_data-single-source

save_data() is the single source of truth for reading the dialog's state (same path on_edit_sync()
uses) - the old manual reconstruction here had no accessor for compare_items/delete_in_target and
silently saved content-only comparison and delete_in_target=false regardless of what the
"Dateivergleich nach:"/"Gelöschte Dateien..." checkboxes actually showed.

## config_dialog_dir

util::pathOnly() only splits at backslashes, so on Unix it discards the whole path and the
dialog would always start in the home directory.

## reload-after-failed-read

read() resets the configuration before it fails, so the previous one is gone from memory: reload
it, otherwise "Speichern" would overwrite the still intact previous file with an empty
configuration. Skipped for a previous file that never existed, which would only report a second,
pointless read error.

## write-result-checked

write()'s return value used to be discarded here (and at its other call sites): a failed save -
disk full, permissions - left the user believing "Konfiguration gespeichert" while the on-disk
file was untouched (the atomic write correctly refuses to overwrite it on failure), and
ask_and_save() would then let the app close right over the lost changes. The checked write now
lives in autosave::save().

## autosave

Every command that changes the configuration ends with autosave::after_change(), so the file is
current the moment the window is - see AutoSave.md. "Datei > Speichern" (menu and toolbar) is
only enabled while Config::changed() is set, which after a change can only mean that the
automatic write failed: the greyed command tells the user that nothing is pending, the enabled
one that a retry is due.

## with_json_extension

GTK does not append the filter's extension, so a name typed without one would produce a file
that the *.json filter hides on the next open.

## confirm_overwrite

The dialog's own overwrite prompt only saw the name the user typed; an appended extension can
still collide with an existing file.

## copy-written-back

found is a copy; write it back under Config's lock via the original name (the dialog may have
renamed it).

## update_background_service_menu-state

The service can also be started or stopped outside of AutoFileSync, so its state is asked for
whenever the menu opens rather than being tracked here. A state that cannot be determined leaves
both commands available: refusing them would lock the user out of a service that may well be
controllable.

## restore-fits-the-screen

The saved geometry may come from a larger screen or from a monitor that is no longer attached;
restored as it was, the window would hang beyond the screen edge or lie on a display that does
not exist. The display is the one holding the saved top-left corner, the primary one when no
display holds it, and the size and position are cut to that display's work area. A saved
position that no display holds is dropped, and the system places the window as on a first
start.

## minimize-instead-of-close

Keep the app (and any running background sync) alive in the tray (minimized if there is no tray) instead of closing - same as
on_view_background(). CanVeto() is false for a forced close (tray "Beenden", OS logoff), which
must always go through regardless of this setting.

## locate_help_book

Anchoring the search at the executable rather than at the working directory is what keeps the
help reachable when a desktop launcher, the autostart entry or a debugger starts the program
from an unrelated directory. An installation puts the book next to the executable, and so does
every build (CMake post build step, Windows post build step); walking up to three directories
still finds a book placed at the root of a build tree. The macOS bundle keeps it among its
resources, and the working directory stays a candidate for callers that rely on it.

## notify

For information that needs no answer - the program keeps running minimised, the help book is
missing - a system notification, not a dialog: it does not interrupt, and it goes away by
itself. The former auto-closing dialog did neither and stayed on top of everything.

## help-path-in-message

Names where the book belongs, not the last place searched: that is where a broken installation
gets repaired.

## taskbar-icon-macos

On macOS wxTaskBarIcon addresses the Dock icon, which the application bundle already supplies as
afs.icns in every size the Dock asks for. Setting it here would replace that with the single
64x64 XPM.

## taskbar-icon-without-tray

Without a system tray (Wayland, or an X11 desktop that has no tray manager) the icon could never be
shown. On Wayland wxTaskBarIcon::SetIcon() still creates a GtkStatusIcon, which only works on X11 and
makes GTK report "gtk_widget_get_scale_factor: assertion 'GTK_IS_WIDGET (widget)' failed", so the
icon is not set at all there.

## hide-without-tray

A hidden window can only be brought back through the tray icon. Without a system tray it would be
lost for good, and a second start is refused by the single instance check, so the window is
minimized instead and stays reachable through the desktop's window list.

## real-shutdown

Always a real shutdown: on_close() already decided to minimize instead and returns before calling
this, so getting here must stop sync and actually exit regardless of the "minimize instead of
close" setting.

## update_sync_state

The second status field belongs to the synchronisation's state (SyncInterface::state_text);
the first keeps the transient messages with their own timer, so a "Konfiguration gespeichert"
never hides what the synchronisation is doing. Refreshed on the timer tick and right after
Start, Stopp, Einmal and Vorschau, so the user does not wait a second for the answer to a click.

## on_view_log

wxExecute reports a command it cannot start through wxLogError, which wxWidgets shows as a
dialog of its own; the user would then see two boxes for one missing editor. Only the
application's box with the message the help describes is kept. Found by
GuiTest.LogDateiAnzeigenOhneEditorZeigtFehler.

## editor_exists

On Unix an asynchronous wxExecute forks first and only the child finds out that execvp
fails; the parent gets a process id either way, so a missing editor would never reach the
error box. The program is therefore checked before the start, the way execvp resolves it: a
name with a slash as given, a bare name through PATH. Windows needs none of this - there
CreateProcess fails in the caller. Found by GuiTest.LogDateiAnzeigenOhneEditorZeigtFehler on Linux.

## on_about

The About box names the copyright holder, the website and the licence: it is the one
place a user of the installed program can find out whom the software belongs to and under
which terms they hold it. The details are on the help page "Lizenzbedingungen".
On macOS the standard About panel is used (wxAboutBox), fed from about_info(); it is native
only while the info holds nothing but name, version, copyright and description, so the
website and the licence are part of the description text. The panel is not a wxDialog, so
the GUI test for the message box skips there and checks about_info() instead. Elsewhere the
message box stays: wxAboutBox would also go native on GTK, outside the modal dialog hook
the GUI tests rely on.

## set_title

The title carries the configuration's path and, while Config::changed() is set, the
"(nicht gespeichert)" marker. With the automatic save that state only remains after a failed
write, and without the marker nothing told the user that the file - the one the background
service reads - still holds the old state. The timer tick refreshes it, so changes made in the grid or in the
dialogs show up without each of them having to call here; SetTitle is skipped while the text is
unchanged so the tick does not repaint the title bar every second. On macOS the window also
shows the state the platform way: the dot in the close button (OSXSetModified) and the file
icon in the title bar (SetRepresentedFilename); both calls are no-ops elsewhere and belong
with SetTitle because they change exactly when the title does.

## ask_and_save

Shared by every command that leaves the in-memory configuration behind - opening another file,
closing, starting the background service - with the question as its argument. Since changes are
saved as they happen, the question only comes up after a failed write. Returns false
only when the user cancelled (extra_style wxCANCEL) or the save failed; "Nicht speichern" is a
decision, not a failure. The buttons say what they do ("Speichern", "Nicht speichern",
"Abbrechen") instead of Yes/No, so the question in the caption needs no re-reading; the
return codes stay wxID_YES/NO/CANCEL, which the GUI tests answer with.

## service-reads-the-saved-file

The service reads the configuration file, not the GUI's memory. A sync disabled in the dialog
but not saved was synchronised by a service started right afterwards. So the start first offers
to save, with Abbrechen to not start at all, and a failed save does not start the service over
the stale file either.

## switch_language

wxWidgets keeps no message ids, only the texts it was given, so a new language means building
every labelled part again: the menu bar, the toolbar and the view, whose column headers are
texts too. Dialogs are built when they open and need nothing. The enabled state of the
synchronisation menu and the start/stop tool reflect a running sync, not the language, and are
carried over. The view is created anew, which drops its selection. SetMenuBar() leaves the
menu bar it replaces to the caller, so rebuild_menu() takes the old one into a unique_ptr
before it creates the new one.

The chat window is created once and kept, with its conversation, so it stays in the old language
until the next start; recreating it would throw the conversation away. The help book is loaded
again in the new language (rebuild_help).

## chat_situation

The status bar's synchronisation state and the background service state, the same texts the
user sees in the window and in the service menu, so that the assistant describes what the user
can check.

## run_proposed_command

Sends exactly the event the menu item sends, so a proposed command behaves like a click on the
menu. The background service items are refreshed first, as when the menu opens. A disabled item
is not run - a proposal must not do what the menu would refuse - but the user learns why: a sync
that already runs, none to stop, or the service's state.

## help_language

The help book follows the catalogue gettext actually uses (translation::catalogue_language()),
not the language that was asked for: where a language has no catalogue, the program speaks
English and so does its help. German pages are in help/, every other language in
help/<language>/; a language without a book of its own gets the English one, and the German
book is the last resort, so that an installation without the English book still has help.

## rebuild_help

A help controller cannot drop the book it has; a new controller with the other book replaces it.
The help provider, which the "?" buttons of dialogs ask, still points to the old controller and
is handed the new one before the old is deleted: rebuild_help() moves the old controller out
of the member first and lets it go at its end.

## phones

The main window opens the pairing dialog and the device list and saves the configuration
after either changed it, like the SSH accounts. The device link (DeviceLink.md) is started at
start-up only when a phone is paired already - a PC that never paired one keeps no port
open - and the pairing dialog starts it on demand. It is stopped first in the destructor,
because its thread reads the configuration the window is about to let go.

## renew_service_password

A background service that cannot log on has an outdated password of its account, usually after
the user changed their Windows password (BackgroundService.md#logon-failure). Naming the cause
leaves the user with the services console to find their way through, so the start asks for the
current password, sets it and tries again - for as long as the logon keeps failing and the
user keeps answering, since a typing error only shows at the next start. After Cancel, or when
the password could not be set, nothing more is reported: the dialog said what is wrong, and a
failed setting has shown its own message.

## set_run_entry

The command is written in quotes and with its terminating zero. Unquoted, a path with a blank
in it - "C:\Program Files\..." - is ambiguous to Windows, which tries "C:\Program.exe" first;
without the zero the value is not a valid string. The path comes from wxStandardPaths, which
has no length limit. Deleting an entry that is not there counts as done.

## google-drive-not-configured

Without a client identifier (GoogleAuth.md#client) a sign-in cannot work. The menu entry then
says so instead of opening a dialog whose button leads to an error page at Google.

## on_new_sync_here

The tree view's context menu on a plain folder, or something dropped on a tree
(Canvas.md#on_dropped): the event carries the path as its string and whether it is the source
side as its int. The dialog opens with that side filled in and everything else as for a new
synchronisation; a single file as the source makes it a synchronisation of that file.

## refresh_item_status

Once per timer tick the view shows the current status of every item
(ItemStatus.md#ItemStatus). The files are read again each time, since the background service
may have written them. A hidden window is skipped.

## problems-in-task-bar

While the window is hidden the icon in the notification area is all the user sees, so its
tooltip names the items whose last pass failed. The icon is only set again when that list
changes - setting it every second makes some desktops redraw the whole area.

## computers

After a pairing the program offers to set up a synchronisation with the new computer at once:
pairing is a means, and a user left alone after it would have to find out that the next step
is the button "Rechner…" in a new synchronisation. The dialog opens with the computer as
target and its name as the name of the item.

## several-selected

The table view can have several rows selected (GridCtrl.md#several-rows); "active" and
"delete" then apply to all of them. Deleting asks once, with the number, instead of once per
synchronisation. "Active" switches all to the opposite of the row the cursor is in, so that a
mixed selection ends up uniform. The other views select one synchronisation, for which
selected_sync_items() gives just that one. Editing needs exactly one: with several rows the
edit command is greyed out in the menu, the toolbar and the table's context menu alike - the
context menu is updated through the main window as well, so a rule of the grid alone would be
overridden there.

## empty_hint

While there is no synchronisation, the view - list, table or tree - is hidden and the hint is
shown in its place (EmptyHint.md#EmptyHint); with the first synchronisation the view comes
back, after the last one is deleted the hint again. Decided on every resize and update, which
is when the view is (re)built or its content changes, and checked again on the status timer
tick (MainWindow.md#refresh_item_status): the configuration can also change without an update
of the window, when it is read in anew, and the hint must not stay behind then. The view stays in existence while hidden,
so that the menus that ask it for a selection keep working - they find none. The hint is built
once, when first needed, and again after a change of language, with the views.

## remembered-view

The view chosen last - list, tree or table - is the one shown at the next start, kept in the
program's settings next to the window's size and position. Before, every start showed the list,
also for a user who always works with the table. An unknown value, from another version, gives
the list. The View menu's radio item is set to match, since it starts on the list.

## update

Brings the window in line with the configuration: the view shown, the hint for an empty
configuration (empty_hint) and the title. Public for whoever changes the configuration from
outside the window, as the GUI tests do.

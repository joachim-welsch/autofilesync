# GuiTest

Module comment for GuiTest.h / GuiTest.cpp.

## entries_of

Name, size, a hash of the content and the time of the last write: a file overwritten with other
content of the same length, or copied over with a new time, is a change as well. The walk
goes on without the directory, so that a test that removed it is reported and TearDown still
runs to its end.

## autosave-undone

The application writes every change to the sandbox's configuration file at once, so a test
that adds an item or changes a setting has changed the file by the time it ends. TearDown puts
the content captured in SetUp back and re-reads it: that undoes the changes in the file and in
memory alike and clears the "unsaved changes" flag that a failed write would leave behind, which
would otherwise make the application ask for saving while it shuts down.

## window-updated

A test that puts synchronisations into the configuration directly has the whole main window
brought up to date, not just the list: with an empty configuration before, the window shows
the hint in place of the view (MainWindow.md#empty_hint), and the list stays hidden until the
window itself is told. The fixture does the same after reading the configuration back.

## list-view-restored

TearDown switches back to the list view: a grid or tree test that fails in the middle, or
that just does not switch back, would otherwise leave every later test without the list
they read, and the fixture is the one place that reaches each test whether it passed or
not.

## both-branches-wxstring

Both branches have to be a wxString: mixing it with a string literal makes the conditional
ambiguous, since either side converts to the other.

## main_window

Typed as MainWindow, not wxFrame: the sync tests read the state of SyncInterface and the menu
through it, and it is the only top-level window the application ever creates. Tests that only
need a frame still get one - MainWindow is a wxFrame.

## GuiTest

Base of every GUI test. It enforces the rule from CLAUDE.md that after a GUI test the
configuration and the source and target file systems are in the same state as before: TearDown()
drops what the test changed in memory and then compares the whole state against the snapshot
taken in SetUp().

## SlowGuiTest

Same fixture, different name: a test that waits for the local language model takes a minute
or two. Every one of them is a chat test, so the fixture is disabled like ChatGuiTest.

## ChatGuiTest

The assistant's quick tests - menu, help sections, empty input, new conversation, hiding the
window - under a name of their own; every SlowGuiTest is a chat test, and these are the rest.
Both fixtures carry gtest's `DISABLED_` prefix, so no run - neither run_gui_tests.sh nor ctest,
whatever filter it is given - executes the chat: it needs the language model (ModelLocation.md)
and a developer working on the synchronisation should not wait for it or fail without it.
`--gtest_also_run_disabled_tests --gtest_filter='DISABLED_ChatGuiTest.*:DISABLED_SlowGuiTest.*'`
runs the chat alone.

## left-open-reported

A dialog the watcher had to cancel after its timeout (ModalDialogWatcher.md#left-open) has
usually already failed the test with the message of the action that went wrong; this report
adds the dialog's name and says that the dialog was abandoned, which the earlier message does
not tell.

## settle-between-tests

TearDown settles the window server (ForegroundApp.md#settle_window_server) before it restores the
state, so the create-and-destroy of modal dialogs in one test does not leave the next test's dialog
stuck off screen on macOS. The progress dialog is handled separately, by reuse in the application
(SyncInterface.md#reuse-progress-dialog), because it is destroyed through wx's deferred deletion,
which a native cycle here does not flush.

## sync-state-removed

A two-way or move-tracking item writes its sync state next to the sandbox configuration
(SyncState.md#sync_state_dir). Restoring the configuration file does not remove it, and a later
test that creates an item of the same name over the same paths would inherit the earlier
test's view of the sides - with a state, a missing file reads as a deletion. The whole state
directory is therefore removed after every test; the sandbox's own configuration has no item
that keeps one.

## sandbox-entries

Besides source and target the names of everything else in the sandbox are compared: a tree a
test built and did not remove, a recycle bin it filled, the files of a pretended phone. Left
out is what belongs to the run and changes with it by design - the configuration directory, the
redirected temp and local directories, known_hosts, the preferences file and the logs. The
configuration directory is AppData on Windows, Library on macOS and .config on Linux; the
application puts its keys there with the first password and the first pairing. On Linux GTK
and GIO add .cache and .local with the first file dialog and the first image, and rename their
metadata journal now and then. Without these names the test that happened to be first at each
of them failed, a different one with every order or filter.

## sync-stopped

A synchronisation that is still running when the test ends is stopped and reported. A test
that gave up waiting for its pass used to leave it running: the pass went on copying while the
next test deleted its directories, and the next test could not start a pass of its own.

## compared-before-restored

The path of the recycle bin, the file name of Config and the language are read before TearDown
puts them back, and compared afterwards. The comparison of items, accounts and devices comes
after the configuration was read again and therefore only tells that restoring worked; the
configuration itself is restored here for every test (#autosave-undone), which is the clean-up
of the test through its fixture.

## title-follows

Reading the configuration again clears the "unsaved" state, but the title of the window is
only set when the application is told to; without this the marker of a test stayed in the
title until a later test happened to refresh it.

## grid-layout-forgotten

The table view remembers its sorting and column widths in the program's settings
(GridCtrl.md#remembered). A test that sorts would otherwise hand a sorted table to the tests
after it, which expect the order of the configuration.

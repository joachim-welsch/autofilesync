# GuiTestSandbox

Module comment for GuiTestSandbox.h / GuiTestSandbox.cpp.

## set_environment_variable

Both blocks are needed: the configuration reads its paths through the CRT environment
(_wdupenv_s), wxWidgets through the Win32 one.

## which-variables-matter

Config::getRootPathname() builds the configuration path from APPDATA and the path it migrates
from out of USERPROFILE; wxGetHomeDir() asks HOME first.

## homedrive-homepath

fsu::home_dir() builds the home directory from HOMEDRIVE and HOMEPATH on Windows, and the
recycle bin's default path hangs on it. Without these two the application under test
emptied into - and a test once emptied - the developer's real `~/.recyclebin`. HOMEPATH
carries the path without the drive and with a leading backslash, the way Windows sets it.

## no-real-cloud-folders

The OneDrive client sets these variables for every process of the user, and the "Cloud…" button
of the synchronisation dialog reads them (CloudFolders.md#onedrive). Emptied, the tests see only
the cloud folders they set up themselves.

## minimal_config

Enough of a configuration to keep the start-up quiet: an unreadable or missing file makes
Config::read() pop up a message box before any test runs. The log path is written with forward
slashes - a Windows path with backslashes would be an invalid escape sequence for the JSON
parser.

## isolate_input_method

Under GTK the application under test would otherwise connect to the desktop's input method
daemon (ibus on GNOME), which then stands between the simulated keystrokes and the text field:
it translates them asynchronously with the input source it currently holds, and the test
process - with a sandboxed configuration and its own idea of an input source - could switch
the developer's keyboard layout through it. GTK's built-in context translates the keystrokes
itself, synchronously, with the layout the keys were looked up in (see UserActions.md). Set
before wxWidgets starts, because GTK reads the variable while it initialises.

## isolate_preferences

The window geometry and the help window's settings go through wxConfig, which does not follow
the redirected environment everywhere: on macOS wxStandardPaths asks the system for the
Preferences folder of the real home, on Windows wxConfig is the registry. A width saved by
an earlier run on a wider screen then put the main window partly beyond the screen edge, and
every click on the synchronisation list landed outside the display. A file in the sandbox
replaces the default before the application initialises, and wxWidgets deletes it with the
other modules at wxEntryCleanup(), before the sandbox is removed.

## config_file

The same place Config::get_root_pathname() derives from the redirected environment, per
platform: APPDATA on Windows, Library/Application Support under HOME on macOS,
XDG_CONFIG_HOME on Linux. A different path here makes every test that reads the saved file
look at a file the application never writes.

## GuiTestSandbox

Throw-away HOME/XDG_CONFIG_HOME for the whole test run, so a GUI test can never read or damage
the developer's real configuration. create() must run before wxWidgets starts: Config and
wxStandardPaths resolve their paths from the environment as soon as the application initialises.

## developer_home

The home directory the test program was started with, remembered before the redirection. Only
for a tool of the developer's machine that a test starts and that must keep its own identity
there, not for anything of the application under test: adb (UsbPhone.md#developer-home).

## use_private_scope

Keeps the sync arbiter of the application under test away from a backgroundsync daemon of the
developer: with the shared lock names a GUI test's synchronisation waits until the daemon's pass
ends, which can take longer than the tests wait for a copy. See SyncArbiter.md#use_private_scope.

## own-process

The test program starts itself a second time: the first process creates the sandbox, hands its
path over in an environment variable and waits; the second one runs the tests in it. When the
second has ended - also after a crash, when it would have removed nothing - the first removes
the sandbox. Before that, every run that was interrupted left its directory in the temp
directory, with up to a gigabyte of the huge-file test in it. Under a debugger the program runs
the tests itself, so that the breakpoints are in the process the debugger started; it then
creates and removes the sandbox itself, as it always did.

## job

On Windows the second process belongs to a job that ends with the first. Stopping the test
program from outside would otherwise stop the process that only waits, and the tests would go
on clicking.

## temp-and-local

TMP and TEMP point into the sandbox, so that what the application or a test puts into the temp
directory - the scratch files of an encrypted target, the lock files, a directory a test makes
there - goes with the sandbox and cannot meet the leftovers of another run. LOCALAPPDATA does
as well: the default log lies there, and the search for cloud folders reads the Dropbox client's
file from it, which made two tests depend on whether the developer uses Dropbox. Windows only;
elsewhere the temp directory is left alone, as the X server and the SSH test user work in it.

## reset_source_and_target

The source with its one file and the empty target, as create() made them. GuiTest puts them
back when a test left them changed, so that the tests after a failed one find the file they
read.

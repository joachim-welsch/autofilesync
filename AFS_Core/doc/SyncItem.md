# SyncItem

Module comment for the module `afs_core.sync_item` (SyncItem.cppm / SyncItem.cpp).

## sync_empty_files_

Without this flag empty files are skipped: a file of size 0 is usually an aborted write, and
copying it over an existing target would lose data.

## warn_if_unreachable_

A source or target that is not there is not an error: a backup disk is plugged in now and
then, a laptop is not always on its home network. Whether the user wants to hear about it is
their call per synchronisation. On, the default, a pass that finds the item unreachable logs
a warning and the GUI shows it after a single run (SyncInterface.md#unreachable-warnings);
off, the pass notes it at info level and moves on. Either way the item is skipped and
nothing is deleted.

## time_tolerance_seconds_

How far apart two write times may be and still count as the same, see
FileDifference.md#time-tolerance. It lives with the comparison criteria because it qualifies
the time criterion and travels with them into FileDifference. DEFAULT_TIME_TOLERANCE_SECONDS
is the value an item gets when the configuration file predates the setting; two seconds is
the coarsest timestamp a common file system (FAT32) stores.

## clone

Deep copy for SyncItem's value semantics; the concrete type stays intact.

## is_excluded

True if `name` (a filename or directory name, not a full path - matching how the existing
wildcard field is applied) matches any exclusion pattern. Patterns use the same */? wildcard
syntax as the wildcard field itself. A name ending in PART_SUFFIX is always excluded: it is a
copy to a phone that was interrupted (SyncFileSsh.md#part-files) and must not travel back to the
PC in a two-way item.

## rename_ssh_account_reference

Updates an embedded SSH account reference in-place (path unchanged) when it matches oldName -
see Config::update_ssh_account_references() for why.

## SshPath-strips-account-prefix

Stores the path without its account prefix ("laptop:/home/x" -> "/home/x"); path() puts the
prefix back.

## SYNC_ITEM_TYPE_NAMES

The key and the message id are separate columns because they answer to different masters: the
key is the German word the configuration has stored since the first version and must never
change again, while the message id only addresses a catalogue entry and may be renamed with the
rest of them. Tying the stored value to the message id once already meant that renaming an id
would silently turn every configured item into SyncItemType::Undefined.

## sync_item_type_from_str

Three spellings have to be understood: the key a configuration file stores, the message id
itself (what an untranslated build displays), and the translated text a dialog hands back.

## ssh-path-without-round-trip

SshPath strips the account prefix itself; the detour over the narrow get_remote_path() only
re-widened the UTF-8 bytes one by one and turned every non-ASCII character into an unencodable
wchar_t.

## rename-account-references

source_/target_ hold a *copy* of the SshAccount taken when the path was set (see
source()/target() above), not a live lookup - so renaming or editing the account in Config
leaves existing items pointing at a name that no longer resolves. Config calls this on every
item after a successful account edit to keep them in sync.

## LastRun

The outcome of the item's last pass in this program: whether source and target were reachable,
how many errors there were and the first of them. Kept on the item like last_sync_, not
written to the configuration, so that the assistant can say why an item is not up to date.

## known_files

How many files the item's sync state knew after its last pass (Synchronize.md#sync-state);
empty for an item without a state.

## track_moves_

Whether a one-way item keeps a sync state so that a file renamed or moved in the source is
renamed in the target instead of copied afresh and deleted (SyncFile.md#renames). A two-way
item has the state anyway and tracks moves always; the flag is for the one-way item that
wants the saving, at the price of the state file. Off by default, like every option that
adds a file next to the configuration.

## conflict_copies_

Whether a two-way item settles a file edited on both sides by keeping both versions
(SyncFile.md#conflict-copies) or, with the option off, leaves the file alone and reports the
conflict as an error on every pass until the user has decided. On by default: nothing is lost
either way, but a conflict that resolves itself into two files the user can see beats an error
line that many never read. Meaningless for a one-way item, whose source always wins.

## watch_changes_

Whether a continuous run watches the item's local directories for changes and runs a pass as
soon as one has settled, instead of waiting for the next tick (Synchronize.md#due). Off in the
flags themselves, so that a configuration from before the option and every test that builds
items by hand keep the tick they were written for; the dialog ticks it for a new item, since
reacting at once is what a user expects of a program that keeps two places the same.

## symlink_mode_

What a pass does with symbolic links. FileContent is what the program always did, and it is
the default for a configuration from before the option, for a value no version knows and for a
new item: a link to a file is copied as the file it leads to, a link to a directory is
skipped. No existing item changes on its own - a followed directory link can pull in a tree
many times the size of the one the user chose. AsLink carries the link itself to the other
side; Follow enters directory links as well. The key in the configuration file is fixed
English and separate from the message id, for the reason given under SYNC_ITEM_TYPE_NAMES.
Unlike an unknown item type, an unknown mode is not an error: it reads as the default.

## max_generations_

How many earlier versions the father-son principle keeps per file; 0 keeps all of them and is
the default, also for a configuration from before the option - no existing item starts
deleting versions on its own (Generations.md#prune). Without the principle the value has no
effect and is kept as entered.

## encrypt_target_

The files are written to the target encrypted (TargetEncryption.md). Off by default and for a
configuration from before the option.

## schedule_

When the item is synchronised on its own (Schedule.md). Stored normalised
(Schedule.md#normalized); not limited by default and for a configuration from before the option.

## max_file_mb_

Files larger than this many megabytes are left out by the item (SyncFile.md#size-filter);
0 is no limit and the default.

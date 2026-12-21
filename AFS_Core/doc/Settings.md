# Settings

Module comment for the module `afs_core.settings` (Settings.cppm / Settings.cpp).

## delete_mode_

Recoverable deletion is the safer default and also what a config file written before this
setting existed falls back to.

## backup_proof_path_

Directory the proofs of backup go into, one file per sync item. Empty means none are written,
whatever a single sync item asks for - there is nowhere to put them.

## language_

The language code of a message catalogue ("de", "en", ...) the user chose. Empty means the
user chose none, and the language the environment names applies - see
translation::set_language().

## reset

Console mode comes from the command line, not from the configuration file, so it survives a
reload of the configuration.

## show_errors_

Errors of a single run are shown in a box unless the user switches them off; warnings and
infos are off unless asked for. A user who never opens the settings should not miss an
unreachable source, but should not be shown every copied file either.

## recycle_bin_days_

After how many days a deleted file leaves the recycle bin for good (BinCleanup.md#bin_cleanup).
0 keeps everything and is the default, also for a configuration from before the option: the
bin is the user's safety net, and it is not shortened without being asked.

## encryption_recipient_

The public key the targets are encrypted for (EncryptionKey.md#recipient). Public, so it may
stand in the configuration file; the secret key never does.

## transfer_limit_kb_

The highest rate for transfers over SSH and to cloud stores in kilobytes per second
(TransferLimit.md); 0 means unlimited and is the default.

## parallel_sync_

Whether several sync items may run at the same time (ParallelSync.md#parallel_sync). Off is
the default, also for a configuration from before the option: one item after the other is the
behaviour every user knows, and running them side by side is something to ask for.

## worker_threads_

How many items may run at the same time when parallel_sync_ is on. 0 is "automatic" and the
default: the number is then worked out on the computer that runs
(ParallelSync.md#worker_count), so a configuration carried to another computer fits there. A
stored number is a wish; what is used is kept within what the computer allows.

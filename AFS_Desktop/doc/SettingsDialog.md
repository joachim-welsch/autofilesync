# SettingsDialog

Module comment for SettingsDialog.h / SettingsDialog.cpp.

## enable_recycle_bin_path

The path has no meaning while files are deleted permanently; showing it as editable would
suggest otherwise.

## on_pick_recycle_bin_path

The directory need not exist yet: RecycleBin::addItem() creates it on demand, so an empty entry
falls back to the bin's default path instead of failing.

## language_index

Entry 0 of the choice is the operating system's language, the others follow
languages::LANGUAGES. A code in the configuration that is not offered (written by a newer
version, or by hand) shows as entry 0, and is kept unless the user picks another entry: OK
alone must not overwrite a choice the dialog merely cannot display.

## recycle_bin_days

The period after which deleted files leave the recycle bin stands below its path and is
greyed out with it while the delete mode is "permanent" (#enable_recycle_bin_path). 0 means
unlimited, which the label says. Ten years is the upper bound.

## transfer_limit

The rate limit for SSH and cloud transfers (TransferLimit.md) in kB/s; 0 means unlimited, which
the label says. The upper bound of about one gigabyte per second is no real limit.

## parallel_sync

Whether several synchronisations may run at the same time (ParallelSync.md#parallel_sync),
and below it, indented, how many at most. The words are the user's - "at the same time" -
and say nothing of threads or cores. The number only means something with the check box
set, so label and choice are greyed out without it. The first entry of the choice is
"automatic" and names the number this computer would use, so the user sees what the default
does before choosing against it; the others run from two to what the computer allows
(ParallelSync.md#max_workers). The setting takes effect with the next pass.

## worker_index

Entry 0 of the choice is "automatic" (stored as 0), entry 1 stands for two, and so on. A
stored number the choice does not offer - from a larger computer, or written by hand - shows
as the nearest entry and is kept unless the user picks another one: OK alone must not
overwrite what the dialog merely cannot display (#language_index).

# TransferLimit

Module comment for the module `afs_core.transfer_limit` (TransferLimit.cppm / TransferLimit.cpp).

## transfer_limit

Keeps transfers to and from servers below the rate the user set
(Settings.md#transfer_limit_kb_), so a large backup leaves room on the line. Local copies are
not limited: nothing but the user's own disks is involved.

## bytes_per_second

The limit in bytes per second, 0 for none. Read from the settings at each use, so a changed
setting takes effect without restarting the synchronisation.

## time_for

How long the given number of bytes takes at the limit. Computed in two steps to stay within 64
bits for files of many gigabytes; no limit owes no time.

## pace

Called by the SFTP loops after each block with the bytes of the current file so far
(SyncFileSsh.md#transfer-limit). The bytes added since the last call are "paid for" with the
time they take at the limit, counted from the moment the previous bytes were paid off, or from
now if that lies in the past - so the rate never exceeds the limit, and a pause earns no credit
for a burst afterwards. A count smaller than the last one is a new file and counts in full; a new file whose first
count is larger is taken for more of the same and is short of the last file's size once, which
for the small files this can happen with is a few milliseconds.
An earlier version measured the average since the start of "the transfer" and took a smaller
count as its start; a file following a smaller one was then never recognised as new and went
unlimited. The state is per thread, as each synchronising thread copies one file at a time.
The wait is taken in slices of a tenth of a second so that a stop request is not kept waiting.
HTTP transfers are paced by curl instead (HttpClient.md#transfer-limit).

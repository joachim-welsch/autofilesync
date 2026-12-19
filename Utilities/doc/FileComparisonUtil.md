# FileComparisonUtil

Module comment for the partition `utilities.filesystem_util:file_comparison` (FileComparisonUtil.cppm / FileComparisonUtil.cpp).

## FileInfoResult
The catalogue of reasons a file operation can fail for, shared by everything that reports a
failure. A reason is more than a text: what follows from it for the rest of the pass is
decided by the reason, not by the place that met it (CopyLog.md#reach). UnknownError stays
the last value - the test that every reason has a text of its own counts up to it.

## ContentComparison
The answer of compare_content() (FilesystemUtil.md#compare_content). The three fields allow
exactly three states:
- equal true: both files were read to the end and match; refusal is OK, refused_file empty.
- equal false, refusal OK: both files were read and differ; refused_file is empty.
- equal false, refusal other than OK: a file could not be opened or read; nothing is known
  about the contents. refused_file names that file exactly as the caller passed it, so the
  caller tells source from destination by comparing with its own string
  (FileDifference.md#not-readable). If both are refused, the first one is named.

A default-constructed value means "differ": a path that forgets to fill it in never lets a
file pass as unchanged and so never skips a copy.

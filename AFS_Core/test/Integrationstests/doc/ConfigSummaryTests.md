# ConfigSummaryTests

Module comment for ConfigSummaryTests.cpp.

Expectations are built with translate() like the summary itself, so they hold with the
catalogue bound (the words of the current language) and without it (the bare message ids).

## only-enabled-options

An option that is off must not be named: the model would otherwise read "Generationenprinzip"
in the line and report the option as set.

## UnreachableLastRunExplainsTheWarning

The pair of tests pins the two readings of an unreachable last run
(ConfigSummary.md#unreachable-explained): with the option on, the line says a warning was
shown and the option is not listed; with it off, the line says the skip was silent and the
option appears among the item's options as the one thing that is off. The assistant needs
both to answer "why here and not there".

## SameConfigurationRendersIdentically

The summary is part of the prompt prefix the KV cache reuses; any nondeterminism (unordered
containers, timestamps) would make every request decode the whole prefix again.

## LastSyncIsGivenInMinutes

The time is relative, in minutes, because the steady clock that drives the sync cycle has no
date, and "how long ago" is what a question about a stale target needs.

## ErrorsOfTheLastRunAreNamedWithTheFirst

The first error stands for the rest, cut to a length that keeps thirty items within the
context window. Compared by its start only, since the cut is the point of the test.

## known-files

The count comes from the LastRun (SyncItem.md#known_files) and is named only when there is
one: an item without a state must not claim to track deletions.

## SymlinkModeIsNamedOnlyWhenItIsNotTheDefault

Like an option that is off, the default way of treating links is not named; a chosen one is,
with the words the dialog uses.

## tolerance

The criterion by time carries its tolerance in seconds, since two items that both compare by
time may still differ in it; a criterion that is off is not named.

## limits

Earlier versions kept, the size limit, the number of exclusions and the time window are each
named with their value,
the window as clock times with two-digit minutes. An item without them names none - "0 MB"
would read as a limit.

## current

current() is describe() of the program's own configuration, items and accounts
(ConfigSummary.md#current), here on a configuration the test put in and takes out again
(ScopedConfig.md#ScopedConfig).

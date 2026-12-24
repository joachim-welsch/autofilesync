# ScopedLocale

Module comment for ScopedLocale.h.

## ScopedLocale

A test that needs translated messages gives the process a locale gettext translates in
(Translation.md#init_locale) for its lifetime; the destructor puts back the locale that was
set before, so the tests that follow see the bare message ids as before. Loading a catalogue
and choosing a language stay with the test.

## FALLBACKS

The fallback locales for a session that names no language. They are the test's own and not
those of a program: Utilities must not import from AFS_Core, and what is tested here is that
translation works in some locale, not which one a program prefers. Any locale the test
machine has generated would do; without one of these three the tests that need a
translation are skipped (#translates).

## translates

Whether gettext translates at all. In the "C" locale it ignores LANGUAGE, which is where the
process stays when the machine has none of the fallback locales - the test then skips or
leaves out what depends on a translation.

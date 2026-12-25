# TranslationTests

Module comment for TranslationTests.cpp.

## LanguageWithoutCatalogueFallsBackToEnglish

Swedish has no catalogue. The message ids are technical keys, so without the English fallback in
translation::init() a Swedish session read "already_running" instead of a sentence. LANGUAGE
stands in for the session language: gettext puts it before LC_MESSAGES, and the test machine
need not have a Swedish locale generated.

## NoChosenLanguageReturnsToEnvironment

Withdrawing a choice must restore the language the environment named at init(), not the one
chosen last nor English: set_language() overwrites LANGUAGE, so init() has to keep the original.

## CatalogueOfThisBuildMatches

The catalogues beside the test binary were compiled by the same build, so the stamps agree;
this is the guard against the build step and the program drifting apart (a renamed entry, a
stamp computed from different files), which would make every installation report a mismatch.

## MissingTranslationIsLoggedOnce

A message id unknown to the catalogue yields one warning naming it, not one per call. The id
carries a clock value because the reported ids are remembered for the whole process - a fixed
id would already be known in a repeated run.

## CatalogueLanguageNamesTheCatalogueInUse

The help book is chosen by this language, so it must name the catalogue gettext actually uses -
after the English fallback that is "en", not the language that was asked for.

## fallback-locales

init_locale() walks the caller's fallbacks only when the session names no language - "C" or
"POSIX" - and takes the first one the system has (Translation.md#init_locale). C.UTF-8
stands in for the locale the system has: unlike de_DE.UTF-8 it needs not be generated. LC_ALL
is set for the call because it outranks whatever the machine that runs the tests has in LANG
and LC_MESSAGES. With no usable fallback the process stays in "C", which is what the other
tests then skip on. "POSIX" is the same locale, but only glibc reports it as "C"; macOS keeps
the name it was given, so the test asks the system for the name it expects.

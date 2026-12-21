#!/bin/bash
# Baut und startet die GUI-Tests von AFS_Desktop unter Linux und macOS -
# Gegenstueck zu run_GUI_Tests.ps1.
#   scripts/run_GUI_Tests.sh                              alle Tests
#   scripts/run_GUI_Tests.sh UsbPhoneSyncTest             eine Testgruppe
#   scripts/run_GUI_Tests.sh GetrenntesHandyWirdAbgewiesen  ein Einzeltest
#   scripts/run_GUI_Tests.sh UsbPhoneSyncTest.GetrenntesHandyWirdAbgewiesen
#   scripts/run_GUI_Tests.sh '*Papierkorb*'               Muster wie bei --gtest_filter
# Alle weiteren Argumente (und alle, wenn das erste mit - beginnt) werden an
# das Testprogramm durchgereicht, z.B.
#   scripts/run_GUI_Tests.sh UsbPhoneSyncTest --gtest_repeat=3
set -e
cd "$(dirname "$0")/.."
RUNNER=./AFS_Desktop/test/GUI-Tests/run_gui_tests.sh
selection=()
if [ $# -gt 0 ] && [[ $1 != -* ]]; then
    name=$1
    shift
    # Ein blosser Name kann Gruppe oder Einzeltest sein - der Filter deckt beides ab.
    case $name in
        *[.*:?]*) selection=(--gtest_filter="$name") ;;
        *) selection=(--gtest_filter="$name.*:*.$name") ;;
    esac
    # Abgeschaltete Tests laufen nur, wenn sie ausdruecklich genannt werden.
    if [[ $name == *DISABLED_* ]]; then
        selection+=(--gtest_also_run_disabled_tests)
    fi
fi
source scripts/configure_ninja.sh
afs_configure_ninja build -DCMAKE_BUILD_TYPE=Debug -DAFS_BUILD_TESTS=ON
cmake --build build --target GuiTests -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu)"
# Google Test meldet Erfolg, wenn der Filter auf nichts passt - ein Tippfehler
# im Namen saehe sonst wie ein bestandener Lauf aus.
if [ ${#selection[@]} -gt 0 ] && ! $RUNNER build/GuiTests --gtest_list_tests "${selection[@]}" | grep -q '^  '; then
    echo "Kein Test passt zu '$name'. Vorhandene Testgruppen:" >&2
    $RUNNER build/GuiTests --gtest_list_tests | sed -n 's/^\([^ ].*\)\.$/  \1/p' >&2
    exit 1
fi
exec $RUNNER build/GuiTests "${selection[@]}" "$@"

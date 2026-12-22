#!/bin/bash
# Builds the Integrationtests with ThreadSanitizer and runs them; any report of the
# sanitizer fails the run. Needs clang and Ninja: g++ 15 cannot build C++ modules
# with -fsanitize=thread (libstdc++ shared_ptr_atomic.h).
#   tools/tsanTests.sh                 the tests that run threads (a few minutes)
#   tools/tsanTests.sh --all           the whole suite (much longer)
#   tools/tsanTests.sh 'WorkerPool*'   a gtest filter of your own
# The build lives in build/tsan (AFS_TSAN_BUILD_DIR overrides) and is incremental.
set -e
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${AFS_TSAN_BUILD_DIR:-$root/build/tsan}"
filter='WorkerPool*:SegmentedTransfer*:ParallelSync*:HostKeyQuestions*:SyncProgress*:TransferLimit*:SyncArbiter*:Synchronize*:CheckPath*:Logging*:Segmented*:WholeFilesServer*:WebDavTest.TheTransferLimit*:WebDavTest.AStopEnds*:S3Test.*'
case "${1:-}" in
    --all) filter='*-SyncStateTest.ALargeTreeLoadsInReasonableTime' ;;  # a time limit means nothing at the sanitizer's pace
    "") ;;
    *) filter="$1" ;;
esac
command -v clang++ >/dev/null 2>&1 || { echo "clang++ fehlt: ThreadSanitizer braucht clang" >&2; exit 1; }
llama=()
[ -d "$root/build/_deps/llama_cpp-src" ] && llama=(-DFETCHCONTENT_SOURCE_DIR_LLAMA_CPP="$root/build/_deps/llama_cpp-src")  # reuse the sources the normal build fetched
if [ ! -f "$build/build.ninja" ]; then
    cmake -S "$root" -B "$build" -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang \
        -DAFS_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug \
        -DCMAKE_CXX_FLAGS="-fsanitize=thread -g -O1" -DCMAKE_C_FLAGS="-fsanitize=thread -g -O1" \
        -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread "${llama[@]}"
fi
cmake --build "$build" --target Integrationtests
cd "$build"
TSAN_OPTIONS="halt_on_error=0 exitcode=66 ${TSAN_OPTIONS:-}" ./Integrationtests --gtest_filter="$filter"

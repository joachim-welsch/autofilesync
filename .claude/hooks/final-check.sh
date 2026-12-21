#!/usr/bin/env bash
# Stop hook for Autofilesync.
# Before Claude finishes: build succeeds, license headers are present and every
# source file is registered in the CMake lists and .vcxproj files.
# Exit 2 makes Claude keep working; after MAX_BLOCKS blocks in a row it gives up
# so an unsolvable problem cannot cause an endless loop.
set -u

MAX_BLOCKS=${AFS_HOOK_MAX_BLOCKS:-3}
input=$(cat)
root=${CLAUDE_PROJECT_DIR:-$(pwd)}
cd "$root" || exit 0

session=$(jq -r '.session_id // "default"' <<<"$input" 2>/dev/null)
state="${TMPDIR:-/tmp}/afs-stop-hook-$session"
[ "$(jq -r '.stop_hook_active // false' <<<"$input" 2>/dev/null)" = true ] || rm -f "$state"
blocks=$(cat "$state" 2>/dev/null || echo 0)

# Skip everything if no relevant file changed (keeps pure chat turns fast)
if git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
  changed=$(git status --porcelain -- '*.cpp' '*.cppm' '*.h' '*.hpp' '*.cmake' 'CMakeLists.txt' '*.vcxproj')
  [ -z "$changed" ] && { rm -f "$state"; exit 0; }
fi

build_dir=${AFS_BUILD_DIR:-build}
problems=""
add() { problems+="$1"$'\n\n'; }

# --- 1. Build ---
if [ -f "$build_dir/build.ninja" ]; then
  if ! out=$(cmake --build "$build_dir" 2>&1); then
    errors=$(printf '%s\n' "$out" | grep -E 'error|Error' | head -n 20)
    [ -z "$errors" ] && errors=$(printf '%s\n' "$out" | tail -n 20)
    add "Build in $build_dir schlägt fehl:"$'\n'"$errors"
  fi
fi

# --- 2. License headers ---
if [ -z "${PYTHON:-}" ]; then
  for candidate in python3 python py; do # Windows: python3 may be the Microsoft Store stub, which fails to run
    "$candidate" -c '' >/dev/null 2>&1 && { PYTHON=$candidate; break; }
  done
fi
if [ -f tools/licenseHeaders.py ]; then
  if ! out=$("${PYTHON:-python3}" tools/licenseHeaders.py --check 2>&1); then
    add "Lizenz-Header fehlen (python tools/licenseHeaders.py --apply):"$'\n'"$out"
  fi
fi

# --- 3. Source files registered in CMake lists and .vcxproj ---
cmake_files=$(find . \( -name '*.cmake' -o -name CMakeLists.txt \) -not -path "./$build_dir/*" -not -path './.git/*')
vcx_files=$(find . -name '*.vcxproj' -not -path "./$build_dir/*" -not -path './.git/*')
vcx_ignore=.claude/hooks/vcxproj-ignore.txt
missing_cmake=""
missing_vcx=""

listed() # $1 = file name, rest = files to search
{
  local pat
  pat=$(printf '%s' "$1" | sed 's/[.]/\\./g')
  shift
  grep -qE "(^|[/\\\\[:space:]\"(])${pat}([[:space:]\")]|$)" "$@" 2>/dev/null
}

while IFS= read -r src; do
  [ -z "$src" ] && continue
  name=$(basename "$src")
  [ -n "$cmake_files" ] && ! listed "$name" $cmake_files && missing_cmake+="  $src"$'\n'
  if [ -n "$vcx_files" ] && ! grep -qxF "$src" "$vcx_ignore" 2>/dev/null; then
    listed "$name" $vcx_files || missing_vcx+="  $src"$'\n'
  fi
done < <(git ls-files --cached --others --exclude-standard -- AFS_Core AFS_Desktop Utilities backgroundsync 2>/dev/null | grep -E '\.(cpp|cppm)$' | grep -v "/$build_dir/" | sort)

[ -n "$missing_cmake" ] && add "Nicht in den CMake-Quelllisten eingetragen (AfsCore.cmake, Utilities.cmake, AfsDesktop.cmake):"$'\n'"$missing_cmake"
[ -n "$missing_vcx" ] && add "Nicht in den .vcxproj-Dateien eingetragen (gewollte Ausnahmen in $vcx_ignore):"$'\n'"$missing_vcx"

if [ -z "$problems" ]; then
  rm -f "$state"
  exit 0
fi
if [ "$blocks" -ge "$MAX_BLOCKS" ]; then
  rm -f "$state"
  printf 'Abschlussprüfung nach %s Versuchen aufgegeben, Probleme bestehen weiter:\n\n%s' "$MAX_BLOCKS" "$problems" >&2
  exit 0
fi
echo $((blocks + 1)) > "$state"
printf 'Abschlussprüfung fehlgeschlagen, bitte beheben:\n\n%s' "$problems" >&2
exit 2

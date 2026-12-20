#!/usr/bin/env bash
# PostToolUse hook (Edit|Write) for Autofilesync.
# Applies license header and clang-format, then checks the rules from CLAUDE.md
# that can be verified mechanically. Exit 2 reports violations back to Claude.
# Steps run sequentially in one script: hooks of one matcher group run in parallel
# and would otherwise rewrite the same file concurrently.
set -u

input=$(cat)
file=$(jq -r '.tool_input.file_path // empty' <<<"$input" 2>/dev/null) || exit 0
case "$file" in *.cpp|*.cppm|*.h|*.hpp) ;; *) exit 0 ;; esac
[ -f "$file" ] || exit 0

root=${CLAUDE_PROJECT_DIR:-$(pwd)}
rel=${file#"$root"/}
case "$rel" in AFS_Core/*|AFS_Desktop/*|Utilities/*|backgroundsync/*) ;; *) exit 0 ;; esac

problems=""
add() { problems+="$1"$'\n'; }

# --- 1. License header (CLAUDE.md: Kommentare, Ausnahme Lizenz-Header) ---
if [ -f "$root/tools/licenseHeaders.py" ]; then
  if ! out=$(cd "$root" && "${PYTHON:-python3}" tools/licenseHeaders.py --apply 2>&1); then
    add "licenseHeaders.py --apply ist fehlgeschlagen:"$'\n'"$out"
  fi
fi

# --- 2. Formatting (function braces on own line, no superfluous blank lines) ---
if command -v clang-format >/dev/null 2>&1 && [ -f "$root/.clang-format" ]; then
  clang-format -i "$file" || add "clang-format ist fehlgeschlagen."
fi

# --- 3. Layer dependencies ---
case "$rel" in
  AFS_Core/*)
    forbidden='^[[:space:]]*(export[[:space:]]+)?import[[:space:]]+afs_desktop|#[[:space:]]*include[[:space:]]*["<][^">]*AFS_Desktop/'
    why="AFS_Core darf nichts aus AFS_Desktop einbinden" ;;
  Utilities/*)
    forbidden='^[[:space:]]*(export[[:space:]]+)?import[[:space:]]+afs_(core|desktop)|#[[:space:]]*include[[:space:]]*["<][^">]*(AFS_Core|AFS_Desktop|backgroundsync)/|#[[:space:]]*include[[:space:]]*["<]AfsCommon\.h'
    why="Utilities darf nichts aus AFS_Core, AFS_Desktop oder backgroundsync einbinden (außer UtilitiesConfig.h)" ;;
  *) forbidden="" ;;
esac
if [ -n "$forbidden" ]; then
  hits=$(grep -nE "$forbidden" "$file" | sed 's/^/  /')
  [ -n "$hits" ] && add "$why:"$'\n'"$hits"
fi

# --- 4. No comment-only lines (license header block at file start excepted) ---
comments=$(awk '
  !body && /^[[:space:]]*(\/\/|\/\*|\*|$)/ { next }
  { body = 1 }
  /^[[:space:]]*(\/\/|\/\*)/ { printf "  %d: %s\n", NR, $0 }' "$file")
[ -n "$comments" ] && add "Zeilen, die nur Kommentar enthalten, sind verboten (Inline-Kommentar hinter den Code, längere Erklärungen ins doc-Verzeichnis):"$'\n'"$comments"

# --- 5. Every #include before the first import (g++ 15) ---
late=$(awk '
  /^[[:space:]]*(export[[:space:]]+)?import[[:space:]]/ { seen = 1; next }
  seen && /^[[:space:]]*#[[:space:]]*include/ { printf "  %d: %s\n", NR, $0 }' "$file")
[ -n "$late" ] && add "#include nach einem import (g++ 15 scheitert daran; alle #include-Zeilen vor den ersten import):"$'\n'"$late"

if [ -n "$problems" ]; then
  printf 'Regelverstöße in %s:\n%s' "$rel" "$problems" >&2
  exit 2
fi
exit 0

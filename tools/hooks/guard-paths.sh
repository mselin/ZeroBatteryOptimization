#!/usr/bin/env bash
# PreToolUse path guard for file-edit tools, shared by Claude Code and Codex.
# Only the three roles below have a lane. A session with no role ("main") and any other
# agent type, the built-in ones for instance, are left to the tool's own permission rules.
set -u

deny() { echo "guard-paths: $1" >&2; exit 2; }
command -v jq >/dev/null 2>&1 || deny "jq is needed to read the hook input: install jq"
# shellcheck source=tools/hooks/lib.sh
. "$(dirname "$0")/lib.sh"

role=$(hook_role) || deny "unreadable hook input"
case "$role" in
  test-author|implementer|reviewer) ;;
  *) exit 0 ;;
esac
paths=$(hook_paths) || deny "unreadable hook input"
[ -z "$paths" ] && exit 0
root=$(hook_root)
cwd=$(hook_cwd)

check() {
  local path=$1 abs rel
  case "$path" in
    /*) abs=$path ;;
    *)  abs=${cwd:-$root}/$path ;;
  esac
  case "$abs/" in
    */../*|*/./*) deny "$path: path must not contain . or .. segments" ;;
  esac
  rel=${abs#"$root"/}
  [ "$rel" = "$abs" ] && deny "$path is outside the project"

  case "$role" in
    test-author)
      [[ $rel == tests/* ]] || deny "test-author may write only under tests/ (got $rel)"
      ;;
    implementer)
      if [[ $rel == tests/acceptance/* || $rel == specs/* ]]; then
        deny "$rel is read-only for the implementer. If the test or spec is wrong, stop and say why."
      fi
      if [[ $rel == .gates/* ]]; then
        deny "$rel is gate configuration. If a gate is wrong, stop and say why."
      fi
      ;;
    reviewer)
      deny "the reviewer is read-only"
      ;;
  esac
}

while IFS= read -r p; do check "$p"; done <<<"$paths"
exit 0

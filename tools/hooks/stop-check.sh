#!/usr/bin/env bash
# Stop / SubagentStop, shared by Claude Code and Codex: an agent may not finish while the fast checks fail,
# but only STOP_CHECK_MAX times in a row. After that it stops and a human decides.
set -u

# shellcheck source=tools/hooks/lib.sh
. "$(dirname "$0")/lib.sh"

key=$(jq -r '(.session_id // "nosession") + "-" + (.agent_id // "main")' <<<"$HOOK_INPUT") || exit 0
role=$(hook_role) || exit 0
# The test author's tests fail by design, and the reviewer changes nothing.
case "$role" in test-author|reviewer) exit 0 ;; esac
max=${STOP_CHECK_MAX:-3}

if ! command -v make >/dev/null 2>&1; then
  jq -n '{systemMessage: "stop-check: make not found, fast checks skipped"}'
  exit 0
fi
cd "$(hook_root)" || exit 0
git rev-parse --git-dir >/dev/null 2>&1 || exit 0

# State lives in the repository's own .git, not under a guessable name in a shared /tmp.
dir=$(git rev-parse --git-path agent-stop-check)
state=$dir/${key//[^A-Za-z0-9_-]/_}   # failures in a row, for this session and agent
passed=$dir/passed                    # the last commit that passed with a clean tree

dirty=$(git status --porcelain 2>/dev/null)
head=$(git rev-parse -q --verify HEAD 2>/dev/null || true)
if [ -z "$dirty" ]; then
  # Nothing uncommitted. If the commit is on the default branch already, this stop is an
  # answer, not a change; if it passed before, there is nothing new to check. What is left
  # is committed work that is not merged yet: an agent that commits for itself is checked here.
  base=$(git symbolic-ref -q --short refs/remotes/origin/HEAD 2>/dev/null || echo origin/main)
  if [ -z "$head" ] || git merge-base --is-ancestor "$head" "$base" 2>/dev/null ||
     [ "$(cat "$passed" 2>/dev/null)" = "$head" ]; then
    rm -f "$state"
    exit 0
  fi
fi

mkdir -p "$dir" || exit 0
if out=$(make --no-print-directory check-fast 2>&1); then
  rm -f "$state"
  [ -n "$dirty" ] || echo "$head" >"$passed"
  exit 0
fi

n=$(cat "$state" 2>/dev/null)
case "$n" in ''|*[!0-9]*) n=0 ;; esac
n=$((n + 1))
echo "$n" >"$state"

if [ "$n" -ge "$max" ]; then
  rm -f "$state"
  jq -n --arg n "$n" '{systemMessage: ("check-fast still failing after " + $n + " attempts. Stopping for human review: the spec or a test may be wrong.")}'
  exit 0
fi

{
  echo "make check-fast failed (attempt $n of $max). Fix the cause."
  if [ -d tests/acceptance ] || [ -d specs ]; then
    echo "Do not edit tests/acceptance or specs. If one of them is wrong, say which and stop."
  fi
  tail -n 40 <<<"$out"
} >&2
exit 2

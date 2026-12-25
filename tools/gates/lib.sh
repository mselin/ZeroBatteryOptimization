#!/usr/bin/env bash
# Shared by the gate scripts. Every gate judges what a change introduces, so
# they all need the same answer to "changed since what?".

# The commit a change is measured against. CI sets GATE_BASE (the merge base
# with the target branch). In a session the working tree is measured against
# HEAD; with a clean tree the last commit is measured against its parent.
gate_base() {
  if [ -n "${GATE_BASE:-}" ]; then
    git rev-parse --verify --quiet "${GATE_BASE}^{commit}" && return 0
    echo "gates: GATE_BASE '$GATE_BASE' is not a commit" >&2
    return 1
  fi
  if [ -n "$(git status --porcelain)" ]; then
    git rev-parse HEAD
  else
    git rev-parse --verify --quiet 'HEAD~1^{commit}' || git rev-parse HEAD
  fi
}

# Files added since the base, untracked ones included. Run from the repository root.
gate_added() {
  { git diff --name-only --diff-filter=A "$1" --; git ls-files --others --exclude-standard; } | sort -u
}

# Lines added since the base as "path<TAB>line<TAB>text", untracked files included.
gate_added_lines() {
  git diff -U0 --no-color --no-ext-diff --diff-filter=ACMR "$1" -- | awk '
    /^diff --git /    { header = 1; path = ""; next }
    header && /^\+\+\+ b\// { path = substr($0, 7); next }
    /^@@ /            { header = 0; split($3, at, ","); line = substr(at[1], 2) + 0; next }
    !header && /^\+/  { if (path != "") { print path "\t" line "\t" substr($0, 2); line++ } }'
  git ls-files --others --exclude-standard | while IFS= read -r file; do
    grep -Iq . "$file" 2>/dev/null || continue
    awk -v path="$file" '{ print path "\t" FNR "\t" $0 }' "$file"
  done
}

# The base commit's files in a scratch directory, read with git archive so that
# nothing under .git is written (a sandboxed agent cannot write there). The gate
# configuration of the change is laid over it: the base is judged by today's
# rules, so tightening a limit does not fail old code.
gate_base_tree() { # base dir
  mkdir -p "$2" || return 1
  git archive "$1" | tar -x -C "$2" || return 1
  rm -rf "$2/.gates"
  if [ -d .gates ]; then cp -R .gates "$2/.gates"; fi
}

# Cache key for a result computed at the base: the commit, the gate configuration and the command.
gate_key() {
  local config
  config=$(find .gates -type f 2>/dev/null | LC_ALL=C sort | xargs cat 2>/dev/null | cksum | tr -d ' ')
  printf '%s\n' "$config" "$@" | cksum | tr -d ' '
}

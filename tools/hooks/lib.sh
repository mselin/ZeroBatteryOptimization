#!/usr/bin/env bash
# Shared by the hook scripts. Works under Claude Code and Codex.
# Reads the hook's JSON from stdin once, into HOOK_INPUT.

HOOK_INPUT=$(cat)

# Role: $AGENT_ROLE when a wrapper sets it (tools/ticket, or a per-phase container),
# else the agent_type Claude Code reports in a subagent or under --agent, else "main".
hook_role() {
  if [ -n "${AGENT_ROLE:-}" ]; then
    echo "$AGENT_ROLE"
  else
    jq -r '.agent_type // "main"' <<<"$HOOK_INPUT"
  fi
}

# Project root. Claude Code exports CLAUDE_PROJECT_DIR; Codex runs hooks in the session cwd.
hook_root() {
  local cwd
  if [ -n "${CLAUDE_PROJECT_DIR:-}" ]; then
    echo "$CLAUDE_PROJECT_DIR"
    return
  fi
  cwd=$(jq -r '.cwd // ""' <<<"$HOOK_INPUT" 2>/dev/null)
  git -C "${cwd:-.}" rev-parse --show-toplevel 2>/dev/null || echo "${cwd:-$PWD}"
}

hook_cwd() { jq -r '.cwd // ""' <<<"$HOOK_INPUT" 2>/dev/null; }

# Paths that a file-edit call touches, one per line.
#   Claude Code: tool_input.file_path, or notebook_path.
#   Codex: apply_patch carries the patch in tool_input.command; the paths are in
#   its "*** Add File:", "*** Update File:", "*** Delete File:" and "*** Move to:" lines.
hook_paths() {
  local direct
  direct=$(jq -r '.tool_input.file_path? // .tool_input.notebook_path? // ""' <<<"$HOOK_INPUT") || return 1
  if [ -n "$direct" ]; then
    echo "$direct"
    return 0
  fi
  jq -r '.tool_input.command? | if type == "array" then join("\n") elif type == "string" then . else "" end' <<<"$HOOK_INPUT" |
    sed -n -E 's/^\*\*\* (Add File|Update File|Delete File|Move to): (.+)$/\2/p'
}

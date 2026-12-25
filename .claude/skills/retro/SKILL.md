---
name: retro
description: Back-propagate what this change taught us into the project's checks.
disable-model-invocation: true
allowed-tools: Bash(git log *), Bash(tools/hotspots *)
---

Recent history:

!`git log --oneline -20`

Where fixes cluster:

!`tools/hotspots "3 months ago" 10`

For each bug, review finding or repeated correction on this branch, propose exactly one guard. Take the first form that fits:

1. a linter or type rule
2. a test
3. a hook
4. one line in a path-scoped rule under `.claude/rules/`

Then propose one existing rule, test or prose line to delete or merge, so the set does not only grow.

Output each proposal as a patch. Do not apply changes to `.claude/`, `tools/` or CI configuration yourself; a human reviews those.

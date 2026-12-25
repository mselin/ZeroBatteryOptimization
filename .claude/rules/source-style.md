---
paths:
  - "src/**"
---

# Source style

Judgment rules only. Anything a linter can check lives in the linter.

- Names: descriptiveness proportional to scope. Exported and module-level names are distinctive enough to search for. Short locals are fine.
- One home per kind of helper: the directories in `.gates/helper-dirs`. Search there before writing a new one.
- Type and model files: a header comment saying what the type represents, its invariants and its units.
- A function over the complexity threshold gets a header comment giving the approach and why, or gets split.
- No comment that restates code. A comment says why: an invariant, a rejected alternative, an external constraint with a link.
- Usage examples are executable (doctest or example test), not prose.
- Decisions go in `docs/adr/`. Rationale for a change goes in its commit message.

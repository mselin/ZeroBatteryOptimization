# Zero Battery Optimization: notes for coding agents

A keyboard-driven power control app for the M5Stack Cardputer Zero, for people who own the device and install
the `.deb` from a release. The app (C++ with LVGL, under `src/`) runs without privileges and only shows state.
Every change to the system goes through one root helper (`helper/zbo-helper`, Python), which the package's
sudoers rule lets the `sudo` group run without a password. `tools/run-simulator.sh` runs the same app on a
desktop, against a made-up device and a stand-in for the helper (`tools/mock-helper`).

Working agreements from the owner, for every agent session in this repository. Claude Code reads this file
through `CLAUDE.md`, Codex reads it directly.

- **Every change goes through a pull request, and the owner merges it.** `main` is protected. Make the change
  on a branch, open a pull request, wait for its checks and say that it is ready. Never push to `main`, never
  merge, and never get round a required check: if something fails, fix it on the branch or say what is wrong.
- **What runs as root is changed conservatively, and tried in the simulator before release.** That is
  `helper/` and `packaging/`: the root helper, the sudoers rule, the maintainer scripts and the boot unit. A
  past release left a device that did not start (see the warning in `README.md`). Make the smallest change that
  does the job, keep the helper's fixed lists of verbs and items, and add no verb, path or sudoers line that
  the owner did not ask for. Run `tools/run-simulator.sh`, use the screens the change touches, and say in the
  pull request what you tried. A passing test does not replace this.
- **Say when the blast radius is high.** `tools/blast-radius origin/main...HEAD` prints `high` when a change
  touches a guardrail (these notes, the agents' settings and hooks, the gates' settings, `.github/`, `tools/`,
  the `Makefile`), the oracle (`specs/`, `tests/acceptance/`) or what runs as root; the paths are in
  `.blast-radius-critical`. Keep a change to a guardrail or to the oracle in a pull request of its own, and
  say in the description that the label is high and why.
- **The reference repository is for ideas only.** `vasilpetrov/cardputerzero-batt-opt` may be read for what a
  tweak does. No code is copied or translated from it. The licence here is GPL-3.0-or-later, and a new source
  file starts with the two SPDX lines the others have.
- **Checks.** `make check-fast` takes seconds, needs no network and compiles nothing: the Python tests of the
  helper and the packaging, the sudoers rule parses, and the gates. A hook runs it before a local session
  stops. Where no hooks load, in a cloud session for one, run it yourself before you push. `make check-full`
  adds shellcheck, the desktop build with the C++ test, and every gate; CI runs the same checks in its jobs.
- **Gates.** A change may not add duplicated code, unused code or a function over the complexity limit (10
  for Python, 15 for C++; the lists and limits are in `.gates/analyze`). The gates judge only what a change
  adds, so old findings stay. A function that is over the limit today passes until its complexity changes,
  and then it has to come under the limit. Search for an existing function before writing one.
  `make check-fast` runs the gates whose analyzers are installed, and CI runs them all. A suppression comment
  (`# noqa`, `// NOLINT`, `cppcheck-suppress` and the like) needs the owner's approval in
  `.gates/suppressions-approved`. If a gate looks wrong, stop and say why: do not work around it.
- **Specs.** Work that needs one has `specs/<id>/spec.md` with numbered acceptance criteria. The tests in
  `tests/acceptance/` are the oracle for a spec: they merge first, in a pull request of their own, and the
  implementation does not change them. The three jobs have a role each: `test-author`, `implementer` and
  `reviewer`, in `.claude/agents/`.
- **Literate style.** Code is written for the person who reads it, in the order that explains it. Before
  editing under `src/`, `helper/`, `tools/` or `packaging/`, read `.claude/rules/source-style.md`; before
  editing under `tests/`, read `.claude/rules/tests.md`. Claude Code loads these by itself; other agents
  follow this line.

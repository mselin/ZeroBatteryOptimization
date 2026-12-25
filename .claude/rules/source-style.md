---
paths:
  - "src/**"
  - "helper/**"
  - "tools/**"
  - "packaging/**"
  - "deploy.sh"
---

# Source style

Judgment rules only. Anything a tool can check lives in the tool: clang-format for the layout of C++, the gates for duplicated, unused and over-complex code.

## A module reads like a text

Literate style: the code is written for the person who reads it, in the order that explains it. There is no tangle step and no second copy of the program: the source file is the text.

A module here is a header with its source file (`power_model.h` and `power_model.cpp`), a Python script, or a shell script.

- A module opens with prose, under the SPDX lines: what it is for, how it is run or who calls it, the idea behind how it works, and what it leaves out on purpose. A reader who stops there knows whether to read on.
  - C++: the opening is in the header, which is what a caller reads. The source file gets an opening of its own only when how it does the work needs saying.
  - Python: the module docstring. A script's docstring also gives its command line, as `helper/zbo-helper` does.
  - Shell: the comment under the shebang line, with a `usage:` line when the script takes arguments.
- The order is the order of the explanation. What the reader came for comes first, then what it needs, in the order it needs it.
  - Python and shell: the entry point or the main function first. Both let a function stand below the code that calls it, so `main()` is defined at the top and called on the last line.
  - C++ header: the public interface first, in the order a caller uses it (create, use, read back), then what is private.
  - C++ source file: the functions in the order the header declares them. The compiler wants a file-local function before its first use, so it sits in an anonymous namespace directly above the function that needs it, not in a block at the top of the file. Constants that the whole file uses stay together at the top.
- Each part of a module starts with a sentence or two on why it is there. The names say what it does.
- One idea to a module. A module that needs "and" to say what it is for is two modules.
- A module takes what it needs from another by including or importing it by name. Nothing is shared through globals.
- Where several modules make one feature, the entry module says in which order to read the others. For the app that is `src/main.cpp`.
- This is for new modules and for the code a change touches. A change does not reorder or re-comment the code around it: an existing module is brought into this shape in a pull request of its own, with no change in behaviour.

## What runs as root

`helper/zbo-helper`, `packaging/sudoers`, the maintainer scripts and the boot unit can leave a device that does not start. Text about them is part of the safety case, so it is kept true.

- The helper's docstring lists every verb. A new verb, item or path is added there in the same change, with what undoes it.
- A comment beside a step that changes the system says what puts it back, and what happens when the step fails half way.
- Nothing the caller passes becomes a path, a unit name or a shell fragment. Where code relies on that, a comment says which check makes it so.

## The rest

- Names: descriptiveness proportional to scope. Names at namespace or module level are distinctive enough to search for. Short locals are fine.
- One home per kind of utility: the directories in `.gates/helper-dirs`. Search there before writing a new one.
- A type that models something on the device gets a comment saying what it represents, its invariants and its units (mA, mV, percent).
- A long or intricate function gets a header comment giving the approach and why, or gets split.
- No comment that restates code. A comment says why: an invariant, a rejected alternative, an external constraint with a link.
- Usage examples are executable (a test), not prose.
- A new source file starts with the two SPDX lines the others have. The licence is GPL-3.0-or-later.
- Ideas may come from `vasilpetrov/cardputerzero-batt-opt`. Code never does: nothing is copied or translated from it.
- Rationale for a change goes in its commit message.

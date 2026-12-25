---
paths:
  - "tests/**"
---

# Tests

- `tests/acceptance/` asserts behaviour stated in a spec, through public interfaces only. Each test names the acceptance criterion it covers.
- The Python tests need nothing but the standard library, no network and no root: `python3 -m unittest discover -s tests` runs them in a second, and `make check-fast` depends on that. They load `helper/zbo-helper` from its file and run it against a made-up root directory and made-up commands, never against the machine.
- A change to the root helper comes with a test for the new behaviour and for how it is undone. A test passing does not replace trying the change in the simulator (`tools/run-simulator.sh`).
- The C++ test (`tests/test_power_model.cpp`) covers the model, which has no LVGL in it. It is built and run by CMake: `make check-build`.
- A test file reads like a text too: its docstring or opening comment says what is tested and against what stand-in, and the fixtures come before the tests that use them.
- A new test class has `Test` in its name. The dead-code gate takes a class in a test file for a test by that.
- Never weaken an assertion to make a test pass. If a test contradicts its spec, stop and report it.

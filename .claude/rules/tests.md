---
paths:
  - "tests/**"
---

# Tests

- `tests/acceptance/` asserts behaviour stated in a spec, through public interfaces only. Each test names the acceptance criterion it covers.
- Never weaken an assertion to make a test pass. If a test contradicts its spec, stop and report it.

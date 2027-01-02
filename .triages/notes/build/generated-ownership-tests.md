---
name: generated-ownership-tests
description: "tests/codegen/ownership.py crosses shapes, parts and early exits; each value made must be dropped once, parts run as written"
updated: 2026-12-27
---

`tests/codegen/check-ownership.sh` builds programs written by `ownership.py`: every `shape_*` (what is built) with every
`part_*` (what goes in) and every stop (`?`, `ret`, `skip`, `exit`, a destroyed coroutine). The generator knows the order
parts must run in, and the judge reads the log: each `make` has one `drop`, parts are alive when used, and what follows a
stop never runs.

**Why:** bugs 92 to 96 were combinations no hand-written test had, and a wrong drop does not show in a gtest, which
checks only that a program compiles.

**How to apply:**
- A new expression that takes owned parts gets a `shape_*` function; a new kind of value a `part_*`. They are found by name.
- To look at one case: `ownership.py emit <dir> <case number>`. The numbers change when a shape or part is added.
- A change to the generator is checked against an older compiler with a known bug: a shape that never fails proves nothing.
- A shape the compiler wrongly refuses goes in `KNOWN` with its bug number, and comes out with the fix.
- It does not check the order values are dropped in (`held-order` in `check-drops.sh` does), which parameter a value
  reaches (`check-evaluation-order.sh`), or that a program is refused (gtests).

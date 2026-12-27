---
name: values-being-built
description: A call, object, tuple or array moves each part in as it is reached; a later part leaving early gets it back
updated: 2026-12-27
---

A call's arguments, an object's and a tuple's or array's elements are moved in one by one, in order
(`mem_utils::MoveIntoBuild`, or a call's own checks with `IntoBuild`). While the rest is checked, the moved symbol's
state keeps what it was before (`MemoryState::BeforeBuild`), and an exit (`OwnedUpToLoop`, a loop's edge) puts it back
(`AbandonedBuilds`), so `f(a, o?)` drops `a` at the `?`. `ValueBuild` ends it once the value is made.

**Why:** a literal's elements were only marked by whatever took it, so one only borrowed or discarded (`f(&[a])`) dropped
`a` twice. Marked in order with nothing kept, an early exit would leak them.

**How to apply:**
- A new ast that builds a value from owned parts opens a `ValueBuild` and moves each with `MoveIntoBuild`.
- Any other write, move or destructure of the symbol, and a join whose paths differ, forgets the earlier state: when in
  doubt it is moved, as a leak is better than two drops.
- An edge gives up only the builds inside the loop it leaves: in `f(a, loop true { exit 3 })` the call is still made.
- A call's arguments are held in parameter order but run as written: walk `ArgsAsRun`, not `Passed().Args`, for anything
  that depends on the order (moves, borrows, code generation).
- A temporary in the same place (`f(mk(), o?)`) is still leaked (open bug 94).

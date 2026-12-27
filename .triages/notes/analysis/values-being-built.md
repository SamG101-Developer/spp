---
name: values-being-built
description: A call, object, tuple or array moves each part in as it is reached; a later part leaving early gets it back
updated: 2026-12-27
---

A call's arguments, an object's and a tuple's or array's elements, and an assignment's values are moved in one by one, in
order (`mem_utils::MoveIntoBuild`), into a `memory_state::ValueBuild`, which holds each part in `FlowState::InBuilds`
until the value is made. An exit that leaves it unmade (`OwnedUpToLoop`, a loop's edge) opens an `AbandonedBuilds`:
- a variable (or a part of one) gets back what that move took, so its scope drops it (`f(a, o?)`);
- a temporary (`f(mk(), o?)`) is recorded in `BodyFacts::HeldParts`; `codegen::HeldParts` spills it as it is generated and
  holds it among the statement's temporaries until the value takes it, so every exit's own drops cover it.

A value finished inside another (`((a, 1), o?)`) is a temporary of the outer one, dropped whole.

**Why:** a literal's elements were only marked by whatever took it, so one only borrowed or discarded (`f(&[a])`) dropped
`a` twice. Marked in order with nothing kept, an early exit leaks them.

**How to apply:**
- A new ast that builds a value from owned parts opens a `ValueBuild`, checks each part and moves it with `MoveIntoBuild`,
  and in stage 11 passes each generated part through one `codegen::HeldParts`.
- An undo takes back the very move that was made (matched by its site), so a later write or a join that changed the
  symbol leaves nothing to undo: when in doubt it stays moved, as a leak is better than two drops.
- Only parts an exit can really leave are held, so ordinary calls generate the same code.
- An edge gives up only the builds inside the loop it leaves: in `f(a, loop true { exit 3 })` the call is still made.
- A call's arguments are held in parameter order but run as written: walk `ArgsAsRun`, not `Passed().Args`, for anything
  that depends on the order (moves, borrows, code generation).

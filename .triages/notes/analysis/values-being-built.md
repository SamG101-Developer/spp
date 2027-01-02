---
name: values-being-built
description: A call, object, tuple or array moves each part in as it is reached; a later part leaving early gets it back
updated: 2026-12-27
---

A call's arguments, an object's and a tuple's or array's elements, and an assignment's values are moved in one by one, in
order (`mem_utils::MoveIntoBuild`), into a `memory_state::ValueBuild`, which holds each part in `FlowState::InBuilds`
until the value is made. An exit that leaves it unmade (`OwnedUpToLoop`) records what it holds in `BodyFacts::HeldParts`;
`codegen::HeldParts` spills each as it is generated and holds it among the statement's temporaries until the value takes
it, so every exit's own drops cover it. A value finished inside another (`((a, 1), o?)`) is one part of the outer one.

A variable moved in is moved where it is written, as in Rust: after `two(w, exit)`, `w` cannot be used, and the exit drops
it. (From 2026-12-27's `17aea0cc` until J.2a it was given back instead, by undoing the move on the edge.)

**Why:** a literal's elements were only marked by whatever took it, so one only borrowed or discarded (`f(&[a])`) dropped
`a` twice. Marked in order with nothing held, an early exit leaks them.

**How to apply:**
- A new ast that builds a value from owned parts opens a `ValueBuild`, checks each part and moves it with `MoveIntoBuild`,
  and in code generation passes each generated part through one `codegen::HeldParts`.
- Only parts an exit can really leave are held, so ordinary calls generate the same code.
- An exit drops everything held first, then the scopes it leaves: in `take(a, { let t = mk(); o? })`, `a` goes before
  `t`, though `t` is newer. Nothing in the block can borrow what is held, so only the order shows.
- An edge gives up only the builds inside the loop it leaves: in `f(a, loop true { exit 3 })` the call is still made.
- A call's arguments are held in parameter order but run as written: walk `ArgsAsRun`, not `Passed().Args`, for anything
  that depends on the order (moves, borrows, code generation).

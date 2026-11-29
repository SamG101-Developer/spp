---
name: memory-state-outside-flows
description: "Where a symbol's memory state lives: the body's flow in Stage 8 (a cmp statement's value is a body of its own), the symbol's own MemInfo (its state as declared) everywhere else"
updated: 2026-11-29
---

A symbol's memory state lives in one of two places. While Stage 8 walks a function or closure body, or a `cmp`
statement's value, it is that body's `FlowState` (`BodyFlow`, set in `FunctionPrototypeAst` / `ClosureExpressionAst` /
`CmpStatementAst::Stage8_CheckMemory`); `StateOf` makes the flow's entry from the symbol's own state the first time the
walk touches it. Everywhere else, `StateOf` returns the symbol's own `MemInfo`, which is its **state as declared**, not
a second live copy.

What runs with no flow (surveyed 2026-11-28 by logging every flow-less `StateOf`/`LoansOf`/snapshot call over ~250
test processes, all of std included):
- **Stage 2:** comp generic parameters (`GenericParameterAst`) and `cmp` statements call `InitializedBy` as they make
  the symbol.
- **Stage 7:** `let` bindings set `AstInitialization`/`AstLastInitialization` (and `AstMoved` when declared without
  a value), function parameters call `InitializedBy`, destructure temporaries set their initialisation sites.

Stage 8 always has a flow, so `SnapshotSymbols`/`SnapshotFlow`/`LoansOf` assert one and `RestoreSnapshot` has one
path. A `cmp` statement's value is checked in a `BodyFlow` of its own (2026-11-29): its value can hold a `case` or a
short-circuit `and`/`or` (`cmp n: Bool = a and b`, a `case` in a `sup` block's `cmp`), which snapshot and join. The
survey had missed those, and module-level ones hit `out.Flow != nullptr` (CI, `CmpStatementAst` and
`TestCompTimeValues` tests). The flow-less `module_cmp_loans` set `LoansOf` used to hand back is gone.

Closure parameters and captures used to be initialised with no flow: `closure-outer`'s parent is the module, not the
enclosing function, and the parameter/capture group was checked before the closure's `BodyFlow` existed. The group's
Stage 8 now stops after entering `closure-outer`; `CheckOwnSymbolsMemory` runs inside the closure's flow. The captures'
effects on the enclosing body go through `CurrentLambdaOuterScope`, so they reach the enclosing function's flow either
way.

**Why:** two storage modes meant every state operation had two implementations; most of them only ever ran one way.

**How to apply:** new Stage 8 code can assume a flow inside a body; code that makes or declares a symbol (Stage 2/7)
writes its state as declared through `StateOf`, which lands on `MemInfo`. Don't add flow-less branches to snapshot
code. To re-survey, give `StateOf`/`LoansOf` a `std::source_location` default argument and log the flow-less callers
with their scope chain (`Scope::NameAsString` up `Parent`).

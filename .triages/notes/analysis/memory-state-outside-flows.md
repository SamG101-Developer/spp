---
name: memory-state-outside-flows
description: "Where a symbol's memory state lives: the body's flow in the memory check (a cmp statement's value is a body of its own), the symbol's own MemInfo (its state as declared) everywhere else"
updated: 2026-12-27
---

A symbol's memory state lives in one of two places. While the memory check walks a function or closure body, a `cmp`
statement's value or a class attribute's default, it is that body's `FlowState` (`BodyFlow`, set in the
`CheckMemory` of `FunctionPrototypeAst`, `ClosureExpressionAst`, `CmpStatementAst` and `ClassAttributeAst`);
`StateOf` makes the flow's entry from the symbol's own state the first time the walk touches it. Everywhere else,
`StateOf` returns the symbol's own `MemInfo`, which is its **state as declared**, not a second live copy.

What runs with no flow (surveyed 2026-11-28 by logging every flow-less `StateOf`/`LoansOf`/snapshot call over ~250
test processes, all of std included):
- **`DeclareNames`:** comp generic parameters (`GenericParameterAst`) and `cmp` statements call `InitializedBy` as they make
  the symbol.
- **Analysis:** `let` bindings set `AstInitialization`/`AstLastInitialization` (and `AstMoved` when declared without
  a value), function parameters call `InitializedBy`, destructure temporaries set their initialisation sites.

The memory check always has a flow, so `SnapshotSymbols`/`SnapshotFlow`/`LoansOf` assert one and `RestoreSnapshot` has one
path. Every place the memory check starts on an expression outside a body opens a `BodyFlow` of its own for it
(2026-11-29): a `cmp` statement's value, which can hold a `case` or a short-circuit `and`/`or` that snapshot and join
(module-level ones hit `out.Flow != nullptr`; CI, `CmpStatementAst` and `TestCompTimeValues` tests), and a class
attribute's default (a call in it read `LoansOf`; std). The survey had missed both: the flow-less `module_cmp_loans`
set `LoansOf` used to hand back hid them, and is gone. A new expression checked outside a body opens its own flow.

Closure parameters and captures used to be initialised with no flow: `closure-outer`'s parent is the module, not the
enclosing function, and the parameter/capture group was checked before the closure's `BodyFlow` existed. The group's
memory check now stops after entering `closure-outer`; `CheckOwnSymbolsMemory` runs inside the closure's flow. The captures'
effects on the enclosing body go through the outer scope it is handed (`CaptureGroup::CheckCaptures`), so they reach the
enclosing function's flow either way.

**Why:** two storage modes meant every state operation had two implementations; most of them only ever ran one way.

**How to apply:** new code in the memory check can assume a flow inside a body; code that makes or declares a symbol (`DeclareNames`, analysis)
writes its state as declared through `StateOf`, which lands on `MemInfo`. Don't add flow-less branches to snapshot
code. To re-survey, give `StateOf`/`LoansOf` a `std::source_location` default argument and log the flow-less callers
with their scope chain (`Scope::NameAsString` up `Parent`).

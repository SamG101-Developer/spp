---
name: meta-guard-heavy-symmetric
description: "CompilerMetaData is saved only through MetaGuard; any stage that sets a heavy (Enclosing*) field takes a heavy guard, in every stage of that ast"
updated: 2027-01-01
---

`CompilerMetaData::Save` and `Restore` are private (N6.6): the only way to snapshot and put back the context is a
`MetaGuard`, so an error raised part way unwinds it. Nothing re-syncs a depth by hand any more (`Depth()` is gone).

A field's struct says who puts it back: a light guard (`MetaGuard(meta)`) restores all of `ExprContext`, a heavy one
`FnContext` too (`EnclosingFn*`, `Facts`, `ClosureRetJoin`), which a light restore lets persist upwards. Nothing is
listed by hand, so a new field needs only a default value and the right struct. What `CompilerMetaData` itself holds
(`CompTimeResult`, `CompTimeReturned`, `IsTestHarness`) no guard restores. **A stage that sets a field of `FnContext`
takes `MetaGuard(meta, true)`, and so does every other stage of that ast that sets one.** A function, coroutine or
closure sets them in analysis, the memory check and code generation alike.

**Why:** a light guard around a heavy set lets it escape. The memory checks of a closure and of a function set `EnclosingFnScope`
under light guards (found 2026-10-25): after a closure, the enclosing function's later `ret` walked
`OwnedUpToFn` (was `CheckLiveUpToFn`) past its own scope to the module, as the closure's scope is not on its chain. Latent (the scopes
past a function hold nothing to discharge), but wrong.

**How to apply:** when adding a stage that sets an `Enclosing*` field, use a heavy guard and check the ast's other
stages match. Clearing the assignment target for a subtree is `meta.ClearAssignmentTarget()`
inside a guard. Codegen has no slot to clear with it since 2027-01-01 (`LlvmAssignmentTarget`, removed): a value is stored by
what takes it, once it is coerced, never by the expression making it, which may be only a part of it. Related:
[[spp-meta-flags-are-per-stage]].

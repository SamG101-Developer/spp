---
name: comp-time-builtin-needing-meta
description: "A comp-time builtin that needs the mutable ScopeManager, the metadata or the call's generic args takes CompTimeCtx first"
updated: 2026-12-04
---

A comp-time builtin is a plain function over its arguments' literal types, registered with `ct::MakeCompTimeFn`.
One that reads more (the call's type or comp arguments, or anything that resolves overloads, as
`drop_utils::NeedsDrop` does through `GetAllFnScopes`, which needs the mutable `ScopeManager` and the
`CompilerMetaData`) takes a `ct::CompTimeCtx const &` as its first parameter: `{Sm, Meta, GnTypeArgs, GnCompArgs}`,
passed to each call (`CompTimeFn::Invoke(ctx, args)`; since 2026-12-04 it is not stored on the builtins' static
table, so no call's context outlives it or is overwritten by a nested call). `MakeCompTimeFn` tells the two forms
apart by overload resolution.
`std.mem.ops.needs_drop` is `NeedsDropAtCompTime(ctx)` in `codegen/builtins.cpp`, registered like any other.

**Why:** before 2026-12-03 the signature machinery (`DetermineCompTimeFnSig_`, four forms) passed only a const
`ScopeManager` and the type arguments, so `needs_drop` was a `CompTimeFn` subclass of its own. The context replaced
the four forms. A builtin that needs `drop_utils` stays in `builtins.cpp`: in `analyse.utils.comp_time_intrinsics`
it would risk an import cycle.

**How to apply:** give the function a `CompTimeCtx const &` first parameter and read what it needs from it; no
subclass. An `_assign` builtin registers its plain operation through `ct::Assigning(...)`, which writes the result
into the first argument. Related: [[comp-time-intrinsic-comp-args-kept]].

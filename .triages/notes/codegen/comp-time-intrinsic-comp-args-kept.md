---
name: comp-time-intrinsic-comp-args-kept
description: "CompTimeCtx::GnCompArgs (a comp-time builtin's comp generic args) is unused but kept on purpose"
updated: 2026-12-03
---

A comp-time builtin that takes a `CompTimeCtx` (`comp_time_intrinsics.ixx`) can read the call's type arguments
(`GnTypeArgs`) and comp arguments (`GnCompArgs`). Only the type arguments are read today (`size_of`, `zero`,
`min_val`, ...); nothing reads `GnCompArgs`, nor `CompTimeCallArgs::GnCompArgs` that fills it.

**Why:** the maintainer keeps them for future builtins that take comp generic arguments (decided 2026-12-03, when
the intrinsics simplify review removed the comp-generic signature forms as dead and they were restored; the forms
were then folded into `CompTimeCtx`, which carries both).

**How to apply:** don't remove `CompTimeCtx::GnCompArgs`, `CompTimeCallArgs::GnCompArgs` or the gathering in
`PostfixExpressionOperatorFunctionCallAst` as dead code. Related: [[comp-time-builtin-needing-meta]].

---
name: alias-params-read-on-demand
description: "An alias taking its parameters from its target gets them at its stage 3; another alias reading it first calls AskParams, else E73 by module or declaration order"
updated: 2026-12-28
---

`type B = A` with `type A[T] = Vec[T]` takes `[T]` from `A`: `_ReadTarget` (the body of
`TypeStatementAst::Stage3_GenTopLvlAliases`) attaches it (`Alias->Params`, `IsParamsFromTarget`). An alias whose stage 3
reads `B` as its carrier (`type C = B`, in `aliases::StatementTarget`) used to see `B` without parameters when `C` came
first, in an earlier module or earlier in the same file, so `C[S32]` was E73 (too many generic arguments).
`StatementTarget` now asks the carrier first (`TypeStatementAst::AskParams`, on `on_demand::DeclPart`): once only, from a
fresh manager at the statement's own scope. One still running is read as it is, and the cycle check rejects the cycle.
`AskTarget` is the same for the target itself (stage 4).

**How to apply:** anything a stage sets on a symbol that another declaration's same stage reads must be made on
demand like this (or moved to an earlier stage); never rely on the walk reaching the declaration first. Tests:
`TestTypeStatementAst.test_valid_alias_taking_parameters_from_an_alias_declared_after_it*`.
Related: [[alias-stamping-rules]], [[module-order-failures]].

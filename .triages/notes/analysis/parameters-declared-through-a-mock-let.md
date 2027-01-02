---
name: parameters-declared-through-a-mock-let
description: "FunctionParameterAst declares its variable through a LetStatementUninitializedAst marked DeclaresParameter; a let check must skip it, and TokLet is never null"
updated: 2026-12-01
---

`FunctionParameterAst::Analyse` makes its variable by building a `LetStatementUninitializedAst` and analysing it, so
every check in `LetStatementUninitializedAst::Analyse` and `LocalVariableSingleIdentifierAst::Analyse` also runs for each
parameter. Telling the two apart by `TokLet == nullptr` does not work: the constructor fills a missing `let` token in
(`SPP_SET_AST_TO_DEFAULT_IF_NULLPTR`). The mock is marked with `DeclaresParameter = true` instead (kept by `Clone`).

**Why:** the value checks (E45, E133, [[abstract-generic-arguments]]) judge a parameter as written, in
`FunctionPrototypeAst::Analyse`. The mock `let`'s type is the parameter's analysed one, which in an instance is
substituted (`T = A`), so checking it there refused instances the call never made (2026-12-01). (`fun f(w: dyn W)` is
E133: `test_invalid_dyn_by_value_parameter`.)

**How to apply:** a rule about variables a user writes with `let` goes in the let statements, skipped when
`DeclaresParameter`; a rule about every local, parameters included, goes in `LocalVariableSingleIdentifierAst`.

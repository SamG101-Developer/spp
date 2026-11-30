---
name: parameters-declared-through-a-mock-let
description: "FunctionParameterAst declares its variable through a LetStatementUninitializedAst; a let check must skip DeclaresParameter, and TokLet is never null"
updated: 2026-11-30
---

`FunctionParameterAst::Stage7` makes its variable by building a `LetStatementUninitializedAst` and analysing it, so
every check in `LetStatementUninitializedAst::Stage7` and `LocalVariableSingleIdentifierAst::Stage7` also runs for each
parameter. Telling the two apart by `TokLet == nullptr` does not work: the constructor fills a missing `let` token in
(`SPP_SET_AST_TO_DEFAULT_IF_NULLPTR`). The mock is marked with `DeclaresParameter = true` instead (since 2026-11-30, for
the `dyn` by-value check, E133).

**Why:** a check meant for written `let`s (E133 on `let w: dyn W`) also refused `fun f(w: dyn W)`, which the design
allows to be written and refuses only at the call. Found in a probe, after a first attempt keyed on `TokLet`.

**How to apply:** a rule about variables a user writes with `let` goes in the let statements, skipped when
`DeclaresParameter`; a rule about every local, parameters included, goes in `LocalVariableSingleIdentifierAst`.

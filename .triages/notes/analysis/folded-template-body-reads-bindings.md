---
name: folded-template-body-reads-bindings
description: "A cmp call folds the template's body: every generic it names is read through CompTimeGns, what the call binds"
updated: 2026-12-30
---

`PostfixExpressionOperatorFunctionCallAst::QueryCompTime` runs the body of `Template()`, not the instance's, and that
body was analysed in the template's terms: `n`, `T`, `Self::zero()`, `Fr[n]`. What they are for the call is in
`CompilerMetaData::CompTimeGns`, a `GenericSubst` of the function's own generics, those of the `sup` block it is in, and
`Self` (id 0), read off the chosen overload's scope (`overload_resolution::BoundGnsOf`). One the overload does not bind
keeps the caller's binding: a method calling another of its block stays in the template, over the same `n`.

The readers: `IdentifierAst` (a comp parameter), the call (its type and comp arguments, `SelfId`),
`PostfixExpressionOperatorStaticMemberAccessAst` (`Self::k`), `type_resolution::ReadCompTimeType` (the type of an object,
array or tuple the body makes, analysed, as that instance may not exist yet), an array's repeat count, and
`case_utils::ResolvePatternChecks` (the members a pattern names).

**Why:** only the function's own comp parameters and nested calls' types were bound, each its own way, so a method of
`sup [cmp n: U32] Fr[n]` folded to the name `n` (open-bugs #117; #64 before it). The bindings are not written into the
parameters' symbols: a callee analysed during the fold (`QueryBody`) would read its template as if `n` had that value.
It runs with a fresh metadata, so with no bindings.

**How to apply:** anything that evaluates a type or a comp name in `QueryCompTime` reads it through `CompTimeGns`. Match
nothing against `Self` to find them: a method of a super class has the subclass as `Self`. Related:
[[evaluators-only-read-their-ast]], [[stage-9-walk-removed]].

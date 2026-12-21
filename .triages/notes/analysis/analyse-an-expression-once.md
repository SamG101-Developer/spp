---
name: analyse-an-expression-once
description: "A written expression is analysed once; a clone analysed beside the original opens scopes no later stage walks, and the walk drifts"
updated: 2026-12-21
---

Each stage walks the scope tree in the order Stage 7 created it. An expression that opens scopes (a closure, `case`,
`loop`, a block) opens a fresh set every time it is analysed, so analysing a **clone** of an already-analysed
expression *as well as* the original leaves one set that Stage 11 never visits. Everything walked after it is then one
set out of step: the ICE lands far from the cause ("Target identifier has no symbol" in a later function, `CmpStatementAst`'s
`sm->CurrentScope == _Scope` assertion, segfaults).

Seen 2026-12-01: a `FunRef`/`FunMut` call built `_CalleeArgGroup` from `AstClone(&lhs)` and analysed it, so
`(|| x)()` broke in every position (statement, value, conditions, operands, `gen`). Fixed by borrowing only a place
(`expr_utils::IsPlace`; a path opens no scopes) and walking a temporary once, as `Lhs`.

Seen again 2026-12-21 (open-bugs #62): a `case` destructuring pattern cloned the analysed subject. A resolved
call's clone skips stage 7 outright (it carries `_OverloadInfo`), so a closure argument opened no scopes there,
while the clone's stage 8 still walked into one: a segfault, and a moved argument counted twice (E5). Fixed by
hoisting the subject (`CaseExpressionAst::_HoistSubject`), as `IsExpressionAst` already did.

**Why:** the drift is silent until something reads `CurrentScope`, so it surfaces as an unrelated ICE.
**How to apply:** when an operation needs a written expression twice, clone only a place, or hoist it
(`expr_utils::HoistOnce`, whose `let` *replaces* the original), or build over the analysed one
(`PostfixExpressionAst::NewOverAnalysedLhs`, no re-analysis). Never analyse a clone and keep walking the original.
To spot it: a probe with a second function after the suspect expression; the ICE appears in that function.
Related: [[scope-manager-walk-api]], [[exhaust-scope-current-scope]], [[ast-clone-carries-cached-analysis]].

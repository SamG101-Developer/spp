---
name: analyse-an-expression-once
description: "A written expression is analysed once; a clone analysed beside the original is checked twice (moves, errors, scopes made)"
updated: 2026-12-24
---

Analysing a **clone** of an already-analysed expression *as well as* the original does everything twice: a move counts
twice (E5), an error can be raised at the copy, and an expression that opens scopes (a closure, `case`, `loop`, a block)
opens a second set.

Seen 2026-12-21 (open-bugs #62): a `case` destructuring pattern cloned the analysed subject. A resolved call's clone
skips stage 7 outright (it carried what the call resolved to, `_Resolved` now), so a closure argument in it was never analysed there, while the
clone's stage 8 still read it: a segfault, and a moved argument counted twice. Fixed by hoisting the subject
(`CaseExpressionAst::_HoistSubject`), as `IsExpressionAst` already did. Since E.4 (2026-12-24) a `case`'s `Cond` is
never analysed: `_Subject`, a copy or the hoisted name, is, and is what `meta.CaseCondition` points at.

**Why:** the clone carries some of the original's results and remakes others ([[ast-clone-carries-cached-analysis]]), so
the two disagree. (Before 2026-12-24 a second set of scopes also put every later stage's scope walk out of step; scopes
are recorded now, [[scopes-recorded-on-asts]].)
**How to apply:** when an operation needs a written expression twice, clone only a place (`expr_utils::IsPlace`), or
hoist it (`expr_utils::HoistOnce`, whose `let` *replaces* the original), or refer to the analysed one
([[analysed-operand-is-shared]], no re-analysis).

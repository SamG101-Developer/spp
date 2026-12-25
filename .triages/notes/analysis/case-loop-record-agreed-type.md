---
name: case-loop-record-agreed-type
description: "case and loop record their branches'/exits' agreed type at stage 7, as TypeAst and TypeRef; InferTypeRef returns the TypeRef by identity"
updated: 2026-12-25
---

A `case`'s type is its branches' join (`case_utils::JoinBranches`), a loop's its `exit`s' and `else`'s
(`type_join::TypeJoin`). Both are recorded at stage 7: the `case`'s in its body's
facts (`BodyFacts::Matches`, with the match plan, which its branches are handed as they are generated), the loop's on
its node (`LoopExpressionAst::_Agreed`, in the join's own `TypeScope`). `InferType` uses the
record instead of joining again, but still works out the rest where it is asked: a `case` falling through is `Void`,
one no path leaves is `!` (`Diverges` depends on the stage, [[diverges-depends-on-stage]]), and the missing-`else`
errors. `InferTypeRef` calls `InferType` and returns the recorded `TypeRef` only when what came back is the recorded
`TypeAst` object itself (pointer identity), so every check still runs and no other answer is replaced.

**Why:** before 2026-12-05 a `case` re-ran `JoinBranches` over every branch on each type query, including twice in its
own codegen and once per branch (codegen-simplify 4.1), with codegen's scope position and meta, which its comment
warned could disagree with analysis. The branch's coercion target is now `meta->LlvmCaseResultType`, a `TypeRef`.

**How to apply:** a type worked out by joining values is recorded where the join runs, with its `TypeRef`; return it
from `InferTypeRef` by identity with the `InferType` result rather than duplicating `InferType`'s conditions. Only
where work repeats: recording a closure's signature (2026-12-06) resolved in the same scope codegen already used,
saved nothing measurable and added a clone fallback path, so it was reverted; the other "TypeAst resolved where
read" sites (tuples, literals, declared types) were closed the same way. Analysing
either again replaces its record; an `AstClone` finds a `case`'s by its id, and a loop's `Clone` copies its own. Related:
[[ast-clone-carries-cached-analysis]].

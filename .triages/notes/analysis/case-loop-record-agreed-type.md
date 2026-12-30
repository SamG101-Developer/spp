---
name: case-loop-record-agreed-type
description: "case and loop record their branches'/exits' agreed type in analysis, as TypeAst and TypeRef; InferTypeRef returns the TypeRef by identity"
updated: 2026-12-27
---

A `case`'s type is its branches' join (`case_utils::JoinBranches`), a loop's its `exit`s' and `else`'s
(`type_join::TypeJoin`). Both are recorded in their body's facts in analysis: the `case`'s in `BodyFacts::Matches`, with
the match plan, which its branches are handed as they are generated, and the loop's in `BodyFacts::Exits`, resolved in
the join's own `TypeScope`. `InferType` answers with the record, or `!` when no path leaves (`Diverges` depends on the
stage, [[diverges-depends-on-stage]]). It never raises: the missing-`else` errors are raised once, at the end of stage
7, unless the value is discarded (`BodyFacts::Discarded`, marked by the parent before it analyses the `case` or loop:
`expr_utils::MarkValueDiscarded`). A discarded `case` may give a value; a discarded loop may not (E142), as an `exit`
is only given one to hand it over. Both only when what they agree on is a value (`AgreedType::GivesValue`: not `Void`,
not `!`); one ending without is `Void`. `InferTypeRef` calls `InferType` and returns the recorded `TypeRef` only when
what came back is the recorded `TypeAst` object itself (pointer identity), so no other answer is replaced.

**Why:** before 2026-12-05 a `case` re-ran `JoinBranches` over every branch on each type query, including twice in its
own codegen and once per branch (codegen-simplify 4.1), with codegen's scope position and meta, which its comment warned
could disagree with analysis. The branch's coercion target is now `CaseExpressionBranchAst::Target::Type`, which the
`case` hands each branch.

**How to apply:** a type worked out by joining values is recorded where the join runs, with its `TypeRef`; return it
from `InferTypeRef` by identity with the `InferType` result rather than duplicating `InferType`'s conditions. Only
where work repeats: recording a closure's signature (2026-12-06) resolved in the same scope codegen already used,
saved nothing measurable and added a clone fallback path, so it was reverted; the other "TypeAst resolved where
read" sites (tuples, literals, declared types) were closed the same way. Analysing
either again replaces its record; an `AstClone` finds it by the node's id. Related:
[[ast-clone-carries-cached-analysis]].

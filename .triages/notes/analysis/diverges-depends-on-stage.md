---
name: diverges-depends-on-stage
description: "Diverges() can answer differently at codegen than at analysis (a gen diverges once a GenOnce is lowered to a fun); never cache it on the AST"
updated: 2026-12-01
---

`Ast::Diverges(sm, meta)` is not a fixed property of an AST: it can read `meta`. `GenExpressionAst::Diverges` is true
only when `meta->EnclosingFnFlavour` is `fun`, which a `GenOnce` coroutine is when it is lowered to a subroutine for
code generation, and not while it is analysed (`cor`). So `case c { gen 1 } else { gen 2 }` followed by `ret` does not
diverge at stage 7, and does at stage 11, where the inner scope must skip the `ret` as dead code. A
`CaseExpressionAst::Diverges` cached at analysis (2026-12-01, case simplification 3.2) handed codegen `false`, and the
`ret` raised E104 (`CoroutinePrototypeAst.test_valid_ret_after_a_case_whose_branches_all_gen_in_gen_once`).

**Why:** caching it looked safe because the plan it depends on is fixed after stage 7; the `meta` it also depends on
is not.

**How to apply:** do not memoise `Diverges` (or `InferType`) on an AST across stages. A value worked out and read
within one stage's walk (a branch's `_BodyDiverges`, set and read in stage 8) is fine.

---
name: diverges-depends-on-stage
description: "Diverges() can answer differently at codegen than at analysis (a GenOnce's gen diverges under kOnce, at codegen only); never cache it on the AST"
updated: 2026-12-22
---

`Ast::Diverges(sm, meta)` is not a fixed property of an AST: it can read `meta`. `GenExpressionAst::Diverges` is true
only when `meta->EnclosingFnKind` is `kOnce`: a `GenOnce` body as it is generated (its `gen` leaves the body for the
caller to finish), and while `CoroutinePrototypeAst::_AfterBody` checks that every path yields. Analysed, the body
is a `kCoroutine`, and code after a `gen` is still reachable (making it diverge there would turn `gen x` then `ret`
into an unreachable-code error). So `case c { gen 1 } else { gen 2 }` followed by `ret` does not
diverge in analysis, and does at code generation, where the inner scope must skip the `ret` as dead code. A
`CaseExpressionAst::Diverges` cached at analysis (2026-12-01, case simplification 3.2) handed codegen `false`, and the
`ret` raised E104 (`CoroutinePrototypeAst.test_valid_ret_after_a_case_whose_branches_all_gen_in_gen_once`).

**Why:** caching it looked safe because the plan it depends on is fixed after analysis; the `meta` it also depends on
is not.

**How to apply:** do not memoise `Diverges` (or `InferType`) on an AST across stages. A value worked out and read
within one stage's walk (a branch's `_BodyDiverges`, set and read in the memory check) is fine.

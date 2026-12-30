---
name: free-functions-walk-in-reverse
description: Free functions are walked last-written-first in every stage; analysis folds analyse the callee ahead (QueryBody)
updated: 2026-12-24
---

`FunctionPrototypeAst` pre-processing replaces each free function with a mock `sup $f ext FunRef...` block inserted at the
**front** of its module's (or sup's) `Members` (`function_prototype_ast.cpp`, the `Members.insert(...begin()...)`
sites). Each one is prepended in turn, so the functions end up in reverse source order, and every later stage walks
them in that order: `g, twice, main` is analysed `main, twice, g`. The user's module was also analysed before std in a
probe.

A comp-time fold run during analysis (`[x; n]` sizes, comp generic arguments via `comp_generics::FoldCompCall`) calls
`QueryCompTime` on the callee's body. If the callee's analysis has not run yet, nodes that desugar in analysis
are empty. `BinaryExpressionAst::_MappedFn` is null, so the fold segfaults in `PostfixExpressionAst::QueryCompTime`. A `cmp
fun` written *after* its use works and one written *before* crashes (`cmp fun twice() -> USize { ret 2_uz * 2_uz }`
then `fun main() -> Void { let a = [1; twice()] }`). Calling the method directly (`2_uz.mul(2_uz)`) does not crash,
because the call's `QueryCompTime` analyses an unanalysed call itself.

Fixed 2026-10-25 (N7.9): the fold's call (`PostfixExpressionOperatorFunctionCallAst::QueryCompTime`) calls
`FunctionPrototypeAst::QueryBody`, which runs the callee's analysis there and then, with a fresh metadata. Analysis
finds it done on reaching it. A body that folds a call to itself raises E3.

**Why:** a fold assumes the callee's body is analysed, and the walk order doesn't make that true.

**How to apply:** any new fold in analysis goes through the call's `QueryCompTime` (or `comp_generics::FoldCompCall`), so it
gets the callee analysed. Don't assume source order when reasoning about which body a stage reaches first. The
walk that waited for callee bodies is gone (N7.11): see [[stage-9-walk-removed]].

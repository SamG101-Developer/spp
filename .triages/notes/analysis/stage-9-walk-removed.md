---
name: stage-9-walk-removed
description: No comp-time stage (it was Stage 9) since N7.11; constants fold in analysis (CmpStatementAst::QueryValue); the QueryCompTime methods are the evaluator
updated: 2027-01-01
---

Since 2026-10-26 (N7.11) there is no Stage 9 walk over the modules: no `kCompTimeResolve`, no
`CompilerBoot::Stage9_CompTimeResolve`, and no overrides on declaration nodes. The remaining methods were renamed
`QueryCompTime` (declared and defined after `CodeGen`), and its base is on `Ast` rather than the
`CompilerStages` mixin, since it is no stage: the default raises E77. They are the comp-time **evaluator** that the
folds call (`FoldedCompAstOf`, a call's `QueryCompTime`, the `cmp` fold). The evaluator walks a `cmp fun` body, so
`TypeStatementAst::QueryCompTime` stays, to step over a local `type` statement's scope. After the memory check comes
monomorphisation.

The walk's three jobs moved into analysis:
- **Constants:** `CmpStatementAst::_AnalyseValue` analyses the value and then folds it, putting the result on the
  symbol (`CompTimeValue`) for any later read. The result is held beside the written value ([[comp-value]]), because
  the memory check reads the written one, walking the scopes analysis built (a `case`).
  Until a constant's analysis, its symbol holds the value as written in `DeclareNames`, never analysed. Folding that segfaulted
  (`[1; b]` with `cmp b = 1_uz + 2_uz`, in either order). So a read (`IdentifierAst::QueryCompTime`, a static member
  access) calls `VariableSymbol::Stmt->QueryValue` first. That runs the statement's analysis on a manager standing on
  its own scope, with fresh metadata, and analysis finds it done later. A cycle (`cmp a = 1_uz + a`) is E3, from the
  in-progress state.
- **Unused comp defaults** fold in `GenericParameterAst::Analyse`, to prove them constant.
- **Annotation target masks** are checked in `AnnotationAst::Analyse` (`_CheckTarget`). The mask is read by its comp
  key (`FoldedCompAstOf`), not by running the `|` call. Running the call ICE'd in practice: `!always_inline` on
  `S32::bit_ior` is checked as that method's own analysis begins, so the fold reached a prototype still being analysed
  (E3 on std's `!annotation(target=...)`).

**Why:** the walk existed only so that callee bodies and constants were analysed before anything folded them.
`FunctionPrototypeAst::QueryBody` and `CmpStatementAst::QueryValue` now do that on demand.

**How to apply:** new comp-time work goes in analysis at the node that needs the value, through the evaluator. A read
of anything declared elsewhere goes through its `QueryValue` or `QueryBody`. Don't fold anything a node's own analysis is in the
middle of. When evaluating while the reached code may still be analysing, prefer the key fold (`FoldedCompAstOf`):
it needs no analysis.

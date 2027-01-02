---
name: query-names
description: What is worked out on demand is QueryX, its work _AnalyseX, its record _XPart; RequireX raises; QueryCompTime keeps nothing
updated: 2026-12-30
---

A part of a declaration that is worked out when first asked for has three names: `QueryX` is what a reader calls, `_XPart`
the `DeclPart` recording it, and `_AnalyseX` the work it runs (`QueryHeader`, `_HeaderPart`, `_AnalyseHeader`). They were
`AskX` and `AnalyseAhead` until 2026-12-30, so older docs and commits say that. "Asked for" stays as plain English.

- `RequireX` is another thing: it raises if the part is not there, and works nothing out (`RequireTypes`, `RequireFields`).
- `QueryCompTime` (was `EvaluateCompTime`) is on demand too, but has no part: it runs again each time, its result in
  `meta->CompTimeResult`. What keeps a constant's value is `CmpStatementAst::QueryValue`.
- What a parent alone calls on its child, with arguments of its own, does not take a stage method's name, or it hides the
  virtual one: `CheckBranch` and `GenerateInto` on a `case` branch, `CheckCaptures` on a closure's captures.

**Why:** one word for one mechanism, and a reader can tell what is kept from what runs again.

**How to apply:** name a new on-demand part this way, and give it a `DeclPart` rather than a flag.

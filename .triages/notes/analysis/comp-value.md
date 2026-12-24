---
name: comp-value
description: "A cmp's value, a repeated array's size and a comp argument are a CompValue: Written (analysed in place) and what it settled to; which each stage works on"
updated: 2026-12-24
---

`CmpStatementAst::Value`, `ArrayLiteralRepeatedElementAst::Size` and `GenericArgumentAst::CompVal` are an
`asts::utils::CompValue`, the counterpart for values of [[declared-type]].

- `Written`: the expression the author wrote, analysed in place but never replaced by its result.
- `Get()`: what it comes to, or `Written` until (or unless) that is known. The normal way to read it.

**Why:** a result used to replace the expression, at a different moment in each: `cmp` waited for stage 8, which walks
the scopes the analysis opened (a `case`).

**How to apply:**
- `cmp` and an array size are evaluated where they are written, so their stages 7 and 8 work on `Written`, and settle
  it again in a clone.
- A comp argument travels into scopes where its expression may mean something else, so everything works on `Get()`,
  and a clone keeps the result.
- A value naming a generic has no result. An array in a template settles as its type's own argument, which carries the
  stamps for the generics it names.

Related: [[array-repeat-size-folding]], [[stage-9-walk-removed]].

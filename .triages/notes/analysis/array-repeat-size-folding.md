---
name: array-repeat-size-folding
description: "[x; n]: a non-literal size is analysed on a copy in its own scope; templates keep it as written for each instance to fold"
updated: 2026-12-24
---

- **Never analyse `Size` in place.** A non-literal size is analysed on a copy (`_AnalysedSize`) in its own `array-size`
  scope, the literal's own (`GetAstScope()`).
- **Templates keep the written size.** In a template (`Scope::IsInTemplate`: the scope chain holds an unbound type or
  comp parameter), the written size is kept for each instance's clone to fold.
- **Elsewhere, fold the copy** in the size scope, and `Size` becomes the literal.
- **Build the `Arr[T, n]` type once** (`_ArrayType`). `InferType` returns it, and never re-analyses at codegen.
- **Checked as:** a `case n == 1_uz { 2_uz } else { n }` size folds to `4_uz` in `f[4_uz]` and to `2_uz` in `f[1_uz]`.
- **Trade-off:** a never-instantiated template does not report a non-constant size.

**Why:** the maintainer rejected a fix for binary operators only ([[prefer-proper-fixes]]); a `case` as the size opens
scopes, so its place in the tree matters.

**How to apply:** an expression that is folded in place needs the same shape: a copy, a scope of its own, and the result
built once.

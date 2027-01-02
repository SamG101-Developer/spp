---
name: array-repeat-size-folding
description: "[x; n]: the size is analysed once, in place, in its own scope; read it through Size.Get(), as the type has it"
updated: 2026-12-25
---

- **The size is analysed in place, once**, in its own `array-size` scope (the literal's, `GetAstScope()`).
- **Templates keep the written size.** In a template (`Scope::IsInTemplate`: the scope chain holds an unbound type or
  comp parameter) the type is given a clone taken before the analysis, for each instance to fold.
- **Elsewhere the type is given the folded literal.** `Size.Written` stays as written.
- **Read the length through `Size.Get()`** ([[comp-value]]): the type's comp argument once there is a type, the written
  size before.
- **Build the `Arr[T, n]` type once** (`ElementsLiteralAst::_Type`, by `_SettleSize`). `InferType` returns it, and never re-analyses at codegen.
- **Checked as:** a `case n == 1_uz { 2_uz } else { n }` size folds to `4_uz` in `f[4_uz]` and to `2_uz` in `f[1_uz]`.
- **Trade-off:** a never-instantiated template does not report a non-constant size.

**Why:** the maintainer rejected a fix for binary operators only ([[prefer-proper-fixes]]); a `case` as the size opens
scopes, so its place in the tree matters. Until 2026-12-24 the size was analysed on a copy, as it was overwritten by
its value.

**How to apply:** keep a folded value beside the written expression, not in place of it.

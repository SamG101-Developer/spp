---
name: super-class-only-sup-generics-are-free
description: "A sup generic only the super class names (sup [T] Mk ext Tag[T]) stays unbound in SuperClsReads; constraint matching solves it (UnifySuperClsFreeGns); fixed 2026-12-21"
updated: 2026-12-21
---

E65 accepts a sup generic that only the super class names (`sup [A: Alloc] StrView ext Eq[Str[A]]`), and attach leaves
it unbound, so `SuperClsReads` gives `Mk`'s super as `Tag[X=T]`. Until 2026-12-21 every matcher treated that `T` as a
fixed type:
- `type_compare::UnmetConstraint`: `Tag[U64]` was never met (E78 in E51).
- `_ReadConstraints` → `UnifyInHierarchy`: an early E78 when the constraint named an already-bound generic (a method's
  `Q: Eq[K]` in `sup [K]`), and `f[K, Q: Tag[K]](&Mk())` bound `K = T`, leaking the block's param (`Opt[T]`).

**Fix:** `type_members::FreeGnsOf(cls, type_scope)` lists the super class's free generics, the union of
`sup_blocks::CallBoundParamsOf` over the type's sup blocks. `UnifySuperClsFreeGns` solves them by unifying the wanted
type against the class as a pattern, constraints checked, so `[T: Copy]` still rejects `Box[Str]`. `UnmetConstraint`
tries it after its `Self` fallback; `UnifyInHierarchy` tries it when the plain unify fails, and drops any binding
naming a free generic when it succeeds, so `K` is not inferred instead of becoming `T`. Tests: the
`*_only_its_super_class_names*` and `*_allocator_generic_super_class*` cases in `TestAstGenericConstraints`.

**Why:** "free" must mean the blocks' own call-bound params, not "named by the class but not by the type". A first
version took the second, and a closure inside a generic function (`FunMut[(T, T), T]`, `T` the function's) lost its
`V = T` binding: std's `Matrix::zip_map` failed with E72, and so did every test that compiles std.

**How to apply:** anything else that matches against a type's super classes reads their free generics through
`FreeGnsOf`. Still not handled: a match needing both sides solved at once (`Pair[K, U64]` against `Pair[S32, T]`):
open-bugs #68, a disabled red test in `TestAstGenericConstraints`.
See [[unify-in-hierarchy-ignores-super-self]] and [[spp-sup-generics-from-receiver]].

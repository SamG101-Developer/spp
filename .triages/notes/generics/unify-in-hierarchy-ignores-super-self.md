---
name: unify-in-hierarchy-ignores-super-self
description: "UnifyInHierarchy read a super class with its Self unread (Mk ext Tag = Tag[X=Self]): false E78 from _ReadConstraints, K inferred as $f; fixed 2026-12-21"
updated: 2026-12-21
---

Until 2026-12-21, `type_members::UnifyInHierarchy` unified each class the given type is superimposed as
(`SuperClsReads`) against the declared type without reading that class's `Self` as the given type. So `sup Mk ext Tag`
(`cls Tag[X=Self]`) was matched as `Tag[X=Self]`, never as `Tag[X=Mk]`. `type_compare::UnmetConstraint` has its own `Self` fallback
(`SubstituteSelfId`), so the authoritative constraint check is fine. Constraint inference (`GenericSolver::
_ReadConstraints`) is not:
- **False E78 (as E51):** in `sup [K] Holder[K] { fun f[Q: Tag[K]](&self, q: &Q) }`, `Holder[Mk]().f(&Mk())` fails.
  The declared constraint is already `Tag[Mk]` (the instance binds `K`), the unification fails, and because the
  constraint names a group type param (the inherited `K`, already bound) the solver raises E78 before
  `_CheckTypeArgConstraints` runs. This hits every std type that gets `Eq` from `ext Eq` (`SizedInteger`, `Str`),
  so `fun get[Q: Eq[K]]` rejects `Q = K`. Free functions miss it, as an unbound `K` unifies with `Self`.
- **Wrong inference:** `fun f[K, Q: Tag[K]](q: &Q) -> Opt[K]` called with `&Mk()` infers `K = $f`: the leaked `Self`
  is read in the callee's scope.
An explicit argument (`sup Mk ext Tag[Mk]`) avoids both. Confirmed 2026-12-21 by printing at the raise site.

The E78 text shows the constraint as written ("introduced here as Eq[Rhs=K]") even when `K` was substituted; a
correct rejection prints the same, so it is no evidence that a binding is missing.

**Why:** found from an SPP-STL triage (borrowed-key `HashMap` lookups need `[Q: Hash and Eq[K]]`) that blamed missing
substitution of `K`.

**Fix:** `UnifyInHierarchy` reads each super class's id through `SubstituteSelfId(cls.Id, given)` before
`UnifyTypeIds`, as `UnmetConstraint` does; its other callers (`ReceiverGns`, `generic_inference.cpp` ~1274) share it.
Tests: the `*_sup_with_self_defaults` and `*_naming_a_sup_generic_*` cases in `TestAstGenericConstraints`.

**How to apply:** a match against a type's super classes must read their `Self` as that type; keep the two readers
(`UnifyInHierarchy`, `UnmetConstraint`) agreeing. SPP-STL can widen `HashMap` lookups to `[Q: Hash and Eq[K]]`.

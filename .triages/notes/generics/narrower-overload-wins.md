---
name: narrower-overload-wins
description: Overloads and sup blocks are ordered by IsWithin (pattern + constraints); the narrower wins a tie, equivalent ones conflict (E23/E60), unordered ones are E52/E60 only where both apply
updated: 2026-11-27
---

Since 2026-11-27 overloads and `sup` blocks that differ only by their constraints or block pattern are told apart by
one relation, "within": A is within B when A's pattern binds B's and B's constraints hold for what they are bound to.
A generic meets the constraints it declares (`UnmetConstraint`), so `[T: A and B]` is within `[T: A]`, and
`sup Foo[S32]` is within `sup [T] Foo[T]`. The relation is `scopes::UnifyTypeIds(..., check_constraints=true)`, read
on the templates (`Scope::NonGnScope`, `GetNonGnImpl`):

- `sup_blocks::IsWithin(a, b, bindings)`: block heads.
- `fn_signatures::IsWithin(fn_a, params_a, fn_b, params_b)`: the enclosing blocks, then each paired parameter type,
  with borrows of either kind treated as the same.

How each place uses it:
- **Declaration conflict, E23** (`CheckForConflictingOverload`): the same signature conflicts only when each is
  within the other. `f[T: A](a: T)` beside `f[T: B](a: T)`, or `f[T]` beside `f[T: A]`, is allowed.
- **Call, E52** (`SelectBestRanked`): when argument ranks and arity looseness tie, the strictly narrower candidate
  wins. Two candidates where neither is within the other stay ambiguous, which can only happen where both apply.
- **Double extension, E60** (`AttachSpecificSuperScopesImpl`): `CheckExtensionHierarchy` returns the twin. The
  narrower block stays attached, and a wider twin is detached together with its class scope (`DetachSupScope`).
  Equivalent or unordered twins are E60.
- **Not covered:** clashing `type`/`cmp` statements between overlapping non-`ext` blocks are still duplicates
  (`CheckConflictingTypeOrCmpStatements`, via `PatternsOverlap`).
- **No implied bounds:** `cls S[T: A]` written as `S[T]` under `sup [T]` is E78. Every generic restates what it uses.

**Why:** the maintainer (2026-11-27): "different constraints shouldn't cause E23, they are different overloads", and
the more-constrained overload wins, for sups as well as functions.

**How to apply:** route any new specificity question through these two `IsWithin`s; don't add another ordering.
`cmp` predicates plug in at `BindComp` (`substitution_unify.cpp`), where comp constraints would be checked as
`BindType` checks type ones. See [[cmp-generic-constraints-design]], [[sup-attach-fixed-point]].

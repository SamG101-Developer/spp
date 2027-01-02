---
name: narrower-overload-wins
description: IsWithin (pattern + constraints, type and comp) orders overloads and every member an instance reaches through several blocks; narrowest wins, none narrowest is an error at the instance
updated: 2027-01-01
---

Since 2026-11-27 overloads and `sup` blocks that differ only by their constraints or block pattern are told apart by
one relation, "within": A is within B when A's pattern binds B's and B's constraints hold for what they are bound to.
A generic meets the constraints it declares (`UnmetConstraint`), so `[T: A and B]` is within `[T: A]`, and
`sup Foo[S32]` is within `sup [T] Foo[T]`. The relation is `scopes::UnifyTypeIds(..., check_constraints=true)`, read
on the templates (`Scope::NonGnScope`, `Template`):

- `sup_blocks::IsWithin(a, b, bindings)`: block patterns, a block's head plus its super class when both are `ext`
  blocks, unified in one pass (a pack of the two). `sup_blocks::BlockBinding(a, b)` is the same unification without
  constraints: `b`'s block generics in `a`'s terms. `fn_signatures::SigTermsOf` renames a sibling block's generics
  through it, so `CallsAlike` pairs methods of twin blocks.
- `fn_signatures::IsWithin(fn_a, params_a, fn_b, params_b)`: the enclosing blocks, then each paired parameter type,
  with borrows of either kind treated as the same. The functions' own generics pair by position only where no parameter's
  type bound one, so `g[T](a: Mk[T])` is within `g[T](a: T)` (2027-01-01; E52 before).

How each place uses it:
- **Declaration conflict, E23** (`CheckForConflictingOverload`): the same signature conflicts only when each is
  within the other. `f[T: A](a: T)` beside `f[T: B](a: T)`, or `f[T]` beside `f[T: A]`, is allowed.
- **Call or function value, E52** (`BestRanked`): when argument ranks and arity looseness tie, the strictly narrower candidate
  wins.
- **Members an instance reaches through several of its blocks at one level** (`sup_attachment::SettleMemberClashes`,
  run once all of an instance's blocks are attached). One rule covers every kind: an `ext` of one super class, a
  `type` / `cmp` statement of one name, a method of one signature. The narrowest block's member is the instance's.
  With no narrowest (equivalent, or unordered and both applying), it is an error at the instance: E60, E14, E23.
  The latter even for a method never called.
  - A wider `ext` is detached (`DetachSupScope`).
  - A wider statement is shadowed: its block is moved after the narrowest's in `DirectSupScopes`, as first-match
    lookup reads that order, and `member_lookup::ClosestScopes` drops a block's candidate that a sibling block's
    narrower one shadows. Members of different super classes at one depth stay E56.
  - A wider method stays, and each call picks the narrowest.
  This replaced the pairwise twin check during attachment (order-dependent) and `CheckConflictingTypeOrCmpStatements`
  (whose template-level overlap test missed unordered blocks that both apply).
- **Call-bound parameters** (2026-11-28): a block parameter its head does not name (`b` in `sup [cmp a: U32, cmp b:
  U32 and b > a] X[a] ext From[X[b]]`, `sup_blocks::CallBoundParamsOf`) is bound only by a call. Its atoms are
  skipped at attachment (`FindUnmetCompConstraint`'s `left_to_use`) and checked where the call infers it.
  `SettleMemberClashes` groups `ext`s whose supers differ only by call-bound parameters (unifying, binding only
  those), and for a group or method pair with any, raises only for two blocks each within the other (E60 / E23), even
  with no instance (the template is settled too). The call orders the rest: narrowest wins, else E52; none met E51.
- **No implied bounds:** `cls S[T: A]` written as `S[T]` under `sup [T]` is E78. Every generic restates what it uses.

**Why:** the maintainer (2026-11-27): "different constraints shouldn't cause E23, they are different overloads", and
the more-constrained overload wins, for sups as well as functions.

**How to apply:** route any new specificity question through these two `IsWithin`s; don't add another ordering.
Both kinds of constraint are checked once the match is whole, each read through every binding
(`TypeBindingsMeetConstraints`, `CompBindingsMeetConstraints`), so `Tag[U]` on `T` reads `U` as what it is bound to.
A variant member chosen during the match also checks the type constraints it settles (`ChoiceMeetsConstraints`), so
one breaking `Copy` is undone and the next tried (`T or Vec[T]` given `Vec[S32]` is `T = S32`); one still naming an
unbound parameter waits for the end, and is not retried.
Until 2026-12-21 type constraints were checked in `BindType`, as written, with `U` the declaring block's own
parameter whatever the order: `sup [T: Tag[Q]] X[T, Q]` was not within `sup [T: Tag[U], U] X[T, U]` (E52, #37). A new kind of block member clash belongs in `SettleMemberClashes`, not in a check of its
own. See [[cmp-generic-constraints-design]], [[sup-attach-fixed-point]].

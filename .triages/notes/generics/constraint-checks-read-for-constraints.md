---
name: constraint-checks-read-for-constraints
description: "A constraint check reads its type with TypeRef::OfForConstraints; TypeRef::Of gives no type for Self-holding ids and a template's own GnSelfId, and no type passed as met"
updated: 2026-11-30
---

`TypeRef::Of(TypeId, scope)` gives no type for two identities a constraint is still checked against:
- one holding `Self` (`Ord[Rhs=Self]`, made when `[T: Ord]` is read): `TypeRef::FromId` refuses `HasSelf` ids by design;
- a template over its own parameters (`Sortable[T=T]`, `Var[Variants]`, its `GnSelfId`): the template is not filed
  in its own `Instances`.

`BindType` (substitution_unify.cpp) treated "no type" as "constraint met", so during attachment every
constraint-gated blanket block (`sup [T: A] T ext X`) attached to those scopes. Since `SettleMemberClashes`
(2026-11-27), any two unordered ones (`[T: A]` / `[T: B]`, same super) were then E60 in every program.
`TypeRef::OfForConstraints` answers both: the symbol filed under a `Self` id (`FindTypeSymbolById`), and the
template for its own `GnSelfId`. `generic_inference`'s argument check reads through it too (it skipped `Self` args).

**Why:** a false E60 blocked SPP-STL's serial port (2026-11-30). The third false match was `!`, see
[[never-meets-constraints-by-is-a]].

**How to apply:** a new constraint check reads its type with `OfForConstraints`, and never treats a null symbol
as met without a reason. To find which type a false E60 comes from, print `scope.LinkedTypeSymbol->FqName()` at the
raise in `SettleMemberClashes`. Related: [[narrower-overload-wins]].

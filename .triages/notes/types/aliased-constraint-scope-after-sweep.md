---
name: aliased-constraint-scope-after-sweep
description: A generic's constraint scopes are attached on first read, via TypeRef::Of; an alias's own LinkedScope is its target's template, which every instance meets
updated: 2026-12-31
---

A generic type parameter's super scopes are the scopes of the types its constraints name, and `UnmetConstraint` and
member lookup on the generic both read them. Until 2026-11-27 they were attached in
`GenericParameterGroupAst::Stage4_ResolveDeclarations` as `FindTypeSymbol(constraint)->LinkedScope`. For a constraint
written through an alias (`T: S32`, `T: PB` with `type PB = Pair[S32, Bool]`), that is the alias symbol, and at stage
4 an alias's `LinkedScope` is its target's **template** scope (`SizedInteger`, `Pair`). Its instance is not made yet:
`TypeRef::Of` and `AliasTarget` both return the alias itself there. The effects:
- `T: S32` met `S64` (`Assignable(S64, SizedInteger)`), so `f1[T: S32]()` and `f1[T: S64]()` were E23 in `./project`;
- `t.first()` on `T: PB` returned the unbound `A`.
Directly written instances (`T: Pair[S32, S32]`) were unaffected.

Since 2026-12-29 they are attached when a parameter's scope is first read (`sup_attachment::AttachOnRead`, on from
`sup_attachment::StartReading`), by `sup_attachment::AttachGnConstraintScopes`, as a type's are. By then `TypeRef::Of` follows the alias to
the instance and makes it. `UnmetConstraint`'s fallback for a generic with no linked scope reads through `TypeRef::Of`
too.

**Why:** an alias's own `LinkedScope` is not the type it names until it is linked, which happens when
something first names it.

**How to apply:** never take `FindTypeSymbol(written)->LinkedScope` for a type that may be an alias before
`StartReading`. Read `TypeRef::Of(written, scope).Symbol` from then on. See [[narrower-overload-wins]].

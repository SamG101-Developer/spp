---
name: constraint-checks-read-for-constraints
description: "A constraint check reads its type to use it, so TypeRef::FindOrMake makes it (blocks attached on read); the 10-09 TypeId refactor used the pure Of and counted 'no type' as met"
updated: 2026-12-22
---

"Does `X` meet `C`" is answered from `X`'s made scope: `UnmetConstraint` reads its attached blocks
(`LinkedScope->GetSupScopes()`, attached on first read). So the check must **read the type to use it**, which is an
instantiation point ([[pure-lookup-blocked-on-typeid]]): `TypeRef::FindOrMake(id, scope)` is what is filed, else
made (`monomorphization::InstantiateForScope`). Two identities are not made:
- one holding `Self` (`Ord[Rhs=Self]`): the one filed where `Self` is bound (`FindTypeSymbolById`);
- a template over its own parameters (its `GnSelfId`, `Sortable[T=T]`, `Var[Variants]`): the template itself. Making
  it as an instance gave an open pack instance that reached codegen (ICE "unhandled type key tag: 11").

`TypeBindingsMeetConstraints` (`substitution_unify.cpp`) and `generic_inference`'s argument check read through it. A
type that still cannot be read meets nothing (`TypeBindingsMeetConstraints`), and is an ICE in the argument check.

**Why:** before 2026-10-09 the check took `TypeRef::Of(type_ast)`, which makes on read. The TypeId refactor
(`fbd9d6d6`, `c527da04`) moved it to `BindType` with the pure `TypeRef::Of(TypeId)` and added `ref.Symbol ==
nullptr or ...`: every unmade type met every constraint. With `SettleMemberClashes` (2026-11-27) any two unordered
blanket `ext`s (`[T: A]` / `[T: B]`) were then E60: at `Ord[Rhs=Self]`, at templates, at `Wrap[T]` from
`sup [T] T ext Wrap[T]`, at the unmade `Tup[Tup[..]]` of polymorphic recursion. Special-casing each (2026-11-30)
was the wrong fix. The third false match was `!`, see [[never-meets-constraints-by-is-a]].

**How to apply:** a new constraint check reads its type with `FindOrMake`, never the pure `Of`, and never treats "no
type" as met. To find which type a false E60 comes from, print `scope.LinkedTypeSymbol->FqName()` at the raise in
`SettleMemberClashes`. Open question: "is a" still uses `Assignable` minus `!`; plain `TypeEq` breaks function-type
variance (a closure returning a variant member meeting `FunMov[(E,), E2]`). Related: [[narrower-overload-wins]].

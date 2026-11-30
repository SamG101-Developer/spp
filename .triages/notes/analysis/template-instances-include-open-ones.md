---
name: template-instances-include-open-ones
description: A template's Instances holds open instances too (a sup header's P[dyn Base, A]); gate "is X used" on HasConcreteInstance
updated: 2026-11-30
---

`TypeSymbol::Instances` holds every instance `FindOrMakeClsInstance` made, open ones included. A `sup` header written
over a pattern (`sup [Base, A: Alloc] Single[dyn Base, A]`) makes an open `Dyn[Base]` when stage 5 loads sup scopes,
in every program that loads the module, used or not. `TypeSymbol::HasConcreteInstance` is set only when a concrete
one is made.

**Why:** `type_members::AnyDynMade` tested `not Instances.empty()`. Once SPP-STL gained the `downcast` sups, the gate
never closed: a dyn-free hello world ran 28k dyn walks (`FindDynHeldByValue`) and every dyn check on the hot path
(2026-11-30).

**How to apply:** to ask "does the program use this type at all" (a pay-only-when-used gate), read
`HasConcreteInstance`, never `Instances.empty()`.

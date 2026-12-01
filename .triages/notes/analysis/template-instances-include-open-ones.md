---
name: template-instances-include-open-ones
description: "A template's Instances holds open instances too (a sup header's P[dyn Base, A]), so it says nothing about use; analysis is never gated on whether a type is used (the AnyDynMade gate was removed)"
updated: 2026-12-01
---

`TypeSymbol::Instances` holds every instance `FindOrMakeClsInstance` made, open ones included. A `sup` header written
over a pattern (`sup [Base, A: Alloc] Single[dyn Base, A]`) makes an open `Dyn[Base]` when stage 5 loads sup scopes,
in every program that loads the module, used or not. So `Instances.empty()` never answers "is this type used".

**Don't gate analysis on use at all.** `type_members::AnyDynMade` (2026-11-30) skipped every `dyn` check until a
concrete `Dyn` instance existed. Generic std code is analysed once, over open types, so a body coercing into
`Single[dyn W]` (`std::serial::poly`) failed E1 in every program that did not itself use `dyn`. Removed 2026-12-01
with `HasConcreteInstance`:
- `type_predicates::IsTypeDyn` is exact and cheap: `TypeRef::Template()` (which answers a class instance from
  `InstanceOf`) against the cached `Dyn` template;
- `type_members::FindDynHeldByValue` is memoised per concrete type (`ClearCaches`, per compile), as value checks
  ask it at every position ([[abstract-generic-arguments]]).
Cost on a dyn-free std compile: +1.4% instructions (cachegrind, 21.37G to 21.66G), IR identical.

**How to apply:** make a check cheap and exact (an identity compare, a memo per concrete type) rather than gating it
on whether a feature is used. Measure with `valgrind --tool=cachegrind` (WSL has no hardware counters for `perf stat`).

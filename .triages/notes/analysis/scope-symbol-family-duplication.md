---
name: scope-symbol-family-duplication
description: "Scope's symbol API: one member per kind where used, unused ones dropped (2026-12-21); bodies are shared where they were copies; FindTypeSymbol stays its own"
updated: 2026-12-22
---

`Scope` (`sources/spp/analyse/scopes/scope.cpp`) declares six near-identical families, a member per symbol kind
(Var / Type / Ns) where one is used: `Add*Symbol` (+`*CheckConflict`), `Rem*Symbol`, `All*Symbols`, `Has*Symbol`,
`Get*Symbol`, and `FindInSupScopesByName*`. Not every family has all three: an unused member is dropped, not kept for
symmetry (see below). About 19 methods where a symbol-kind-parameterised implementation would do.

**Why deferred (decided 2026-08-28):** `FindTypeSymbol` is the profiled hot path — see [[spp-perf-hot-path]] — and
is not actually parallel to its siblings: it alone does the `ShiftForNamespacedType` shift for namespaced names and
answers a name with arguments through `Instances` (by identity). It once also carried a lookup cache
(`TryCachedLookup`/`RememberLookup` on `TypeLookupGeneration`); that is gone (checked 2026-12-03). `FindVarSymbol`
follows aliases and the stamped `CompId`; `FindNsSymbol` searches no sups. Templating the family risks pessimising the
one function that matters most.

**How to apply:** revisit only with a profile in hand, and keep `Get*`/`All*` out of any first pass. The trivially
identical ones (`Rem*`, `Has*`, `FindInSupScopesByName*`) can be consolidated safely and independently. See
[[generic-leak-shared-instantiations]] for how tangled this area is in practice.

**Consolidated where it was copying (2026-10-25, N6.8):** the members stay, one per kind used, but no longer repeat each
other's bodies: `Has*` are `Find* != nullptr`, `GetAll*Symbols` call one file-local `AllSymbols` (a table member
pointer), the var and type `Add*CheckConflict` share `RaiseIfDuplicate`, and the sup search is the
`FindInSupScopesByName` template. Still separate on purpose: `FindTypeSymbol` (namespace shift, instances),
`FindVarSymbol` (alias, stamped identity).

**Unused members were removed (maintainer, 2026-12-21):** `AddNsSymbolCheckConflict`, `RemNsSymbol` and
`HasTypeSymbol` had no callers and went in the type-system reduction (`a4aed327`), reversing the 2026-10-16 decision
to keep them for symmetry ("leave them (api symmetric)").

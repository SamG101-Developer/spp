---
name: getsupscopes-snapshot
description: "GetSupScopes returns a SupScopeList snapshot (a const& was a UAF); valid by per-scope edit versions, its Token keyed by caches; an identical rewalk keeps the list; unattached scopes are stale"
updated: 2026-12-31
---

`Scope::GetSupScopes()` used to return `Vec<Scope*> const&` into `_SupScopesCache`, on the claim "no caller walks its
super scopes again while holding the reference". False: `SuperClsRefs` loops it and calls `TypeRef::Of` ->
`ReadIn` -> `CanonType` -> `FindInSupScopesByParam` -> `GetSupScopes()` on the same scope after the
`TypeStructureGeneration` moved (lazy attach), and the move-assign freed the vector mid-loop. Showed as a
layout-dependent SIGSEGV in `TestNicheSuperimpositions.test_blanket_sup_with_constraint[_excludes_non_conforming]`
(which of the two crashed changed per build; ASAN pinned it).

Fixed 2026-10-05 in `GetSupScopes` itself (the maintainer: not per caller): the cache is `Shared<Vec<Scope*> const>`, replaced
not overwritten, and the answer is `SupScopeList` (owns the shared ptr; begin/end/size/IsEmpty + implicit
`Vec const&` conversion). A value type, not `*shared_ptr`, because range-for temporary extension (P2718) is not on MSVC.

**How to apply:** never hand out a reference into a cache that a lookup can rebuild; any analysis call can attach
sups ([[sup-attach-fixed-point]]).

**Validity (2026-12-04, scopes-simplify 3.1).** A scope's direct sups change only through `Scope::EditSups`, which
stamps that scope with the next `SupEditCount`. The cached list stays valid while no scope on it (the scope itself
included) is newer than the walk's start, rather than until any edit anywhere. Caches built off it (the
abstract-methods memo, `MethodsOf`'s table, `CopyableCache`) key on `SupScopeList::Token()`, not on the list's contents.
Two traps, both hit:
- **Unattached scopes are stale.** Lazy attachment happens inside the walk (`GetDirectSupScopes`), and the old
  rewalk-after-every-edit did it as a side effect. A list holding a scope that isn't attached yet, once
  super scopes can be read (`on_demand::CanReadSups`), has to rewalk, or that scope's methods stay missing (std failed with E62).
- **An identical rewalk keeps the old list.** Most rewalks after an edit find the same list. A fresh `Shared` each
  time changed the token, so every keyed cache recomputed: +26% instructions on generic-depth. `GetSupScopes` keeps
  `_SupScopesCache` when the new walk compares equal.

**Why:** the token is only as good as the list's identity being stable; staleness must cover anything the walk itself
would change. **How to apply:** a new cache over sup scopes keys on the token; a new mutation of `_DirectSupScopes`
goes through `EditSups`.

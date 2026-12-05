---
name: instance-declared-in
description: "A concrete class instance's ScopeDefinedIn is its template's; one over the asker's generics keeps the asker's scope, which its sup matching needs"
updated: 2026-12-04
---

`monomorphization.cpp` (the new class symbol in the class-instance path) declares a concrete instance (`Vec[S32]`)
in its template's `ScopeDefinedIn`. An instance over the asker's own generics (`Tup[T, U]` inside `zip[U]`) keeps the
asking scope (`sm->CurrentScope`). `AttachSpecificSuperScopesImpl` matches an instance's sup patterns "in" its
`ScopeDefinedIn`, lazily, long after it was made.

**Why:** all instances at the template broke std (E25 in `iterator.spp` `zip`: `Tup[T, U]` matched where `T`/`U` mean
nothing). All instances at the asker could leave a concrete instance pointing at a discarded body scope, since a
function's body scopes are rebuilt per instantiation (scopes-simplify 3.5).

**How to apply:** don't "fix" a non-concrete instance's `ScopeDefinedIn` to the template's. Code that needs the
template's declaration scope for any instance should read it from `InstanceOf`.

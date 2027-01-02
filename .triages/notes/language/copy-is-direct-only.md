---
name: copy-is-direct-only
description: "Copy is never taken from a super class: each class writes its own `ext Copy`; TypeSymbol::IsCopyable is the one answer, for moves and for `T: Copy`"
updated: 2026-12-28
---

If `A` is `Copy` and `B` superimposes `A`, `B` moves. It is `Copy` only with its own `sup B ext Copy { }`
(or `!extends[Copy]()`), generic or not. So `T: W`, where `W` is `Copy`, does not make a `T` copyable either. The common case is a callback: `F: FunRef[..]` can be called any number of times,
but passed on by value only once; `F: FunRef[..] and Copy` says it is copied about. That is intended (it is explicit).

**Why:** the maintainer's rule (2026-12-28): writing it again on `B` gives finer control over what is copied.

**How to apply:** ask `TypeSymbol::IsCopyable` / `TypeRef::IsCopy`, which read the direct `sup` scopes. Never look for
`Copy` in `GetSupScopes()`, which is the whole chain; `type_compare::UnmetConstraint` asks `IsCopy` for `T: Copy`.
Related: [[zero-type-implies-copy]], [[markers-only-from-own-package]].

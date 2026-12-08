---
name: comp-params-swapped-receiver-e51
description: "Fixed 2026-12-06: inside P[a, b]'s block, a call on P[b, a] was E51, then an unswapped result (E1); one param id is both the block's own and its value"
updated: 2026-12-06
---

Inside `sup [cmp a, cmp b] P[a, b]`, a method call on the class with the block's parameters permuted (`P[b, a]().flip()`)
is the one case where a binding's value is a parameter the same scope binds: the block instance for `P[b, a]` binds
`a := (outer) b`, `b := (outer) a`, and "outer b" has the same id as the block's own `b`. Found 2026-12-06 in SPP-STL's
matrix (`Matrix[T, m, n]::from_rows(cols).into_transposed()` inside `Matrix[T, n, m]`'s block). Fixed in two places:

1. **`BindInstance` keys every comp binding before registering any** (E51). `CreateGnCompSymbol` re-keys a value in
   the scope being bound (on purpose: it resolves outer bindings, `w` to 32), so binding one at a time let `b := a` read
   `a` as the just-registered `a := b`, and the instance's head keyed `P[b, b]`. Types are still registered first, as a
   comp parameter's declared type (`cmp n: T`) reads the bound `T`.
2. **`ReceiverGns` drops what the instance already binds** (E1, unswapped result). It unifies the receiver against the
   block instance's head, which names bound parameters by their values. A declared `Param` key reads as a variable, so
   those values were "bound" too, normally to another scope's ids that `BindingsFor` filters out. Here they were the
   block's own, so `a := a`, `b := b` survived, beat `BoundGnsOf`'s swap, and the call took the identity instance (return
   type keyed in the template, so unswapped). The result is now exact for types as well. Before, the type form only
   passed by accident.

**Why:** only a template naming itself with its parameters permuted makes a value equal to a parameter of the scope
it is bound in.

**How to apply:** a value naming the binder's own parameter ids means the outer ones. Bind simultaneously, and never
let a bound instance's values act as variables. Tests: `TestTypeCompSymmetry.test_{valid,invalid}_*_swapped_*` and
`*_rotated_*` (strict: the unswapped result must be E1).

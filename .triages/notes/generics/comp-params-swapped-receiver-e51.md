---
name: comp-params-swapped-receiver-e51
description: "Open: inside sup [cmp a, cmp b] P[a, b], any method call on a P[b, a] is E51 (receiver shown as Self, params not inferred); the type form passes"
updated: 2026-12-06
---

Inside `sup [cmp a: USize, cmp b: USize] P[a, b] { ... }`, calling any method on a receiver of the same class with
the block's comp parameters swapped (`P[b, a]().nothing()`) is E51: the candidate reads "generic parameter not
inferred" and the receiver is printed as `Self`. Found 2026-12-06 in SPP-STL's matrix (`Matrix[T, m, n]::from_rows(cols)
.transpose()` inside `Matrix[T, n, m]`'s block). Still open, cause not traced.

What passes: the type form (`Q[B, A]().nothing()` in `sup [A, B] Q[A, B]`), `P[a, b]()` and `Self()`, a partly
concrete `P[b, 5_uz]()` (with the right values at run time, so comp bindings are not captured by the instance's own
parameter names), a one-parameter class, and the same call from outside the block (concrete, or in a generic free
function). So it is the template analysis of a receiver whose comp arguments are the block's own parameters permuted.

**Why:** comp generics should mirror type generics ([[type-comp-symmetry-helpers]]); this is a gap in that symmetry.

**How to apply:** until fixed, do the work in a free generic function (SPP-STL's `transposed_rows`), whose
parameters are its own. Red test: `TestTypeCompSymmetry.test_valid_comp_params_swapped_receiver_inside_own_block`
(beside the passing type form).

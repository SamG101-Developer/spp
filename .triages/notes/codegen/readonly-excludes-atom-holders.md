---
name: readonly-excludes-atom-holders
description: "A & parameter is readonly (functions and closures alike) unless self or its pointee holds an Atom by value"
updated: 2026-12-05
---

`codegen::BorrowParamAttrs` (llvm_fn) gives every borrow parameter its attributes, for a function's definition and a
closure's alike. A `&` parameter is `readonly` unless it is `self` (the method may be what writes: `Atom::store`
takes `&self`) or its pointee holds an `Atom` by value: is one, or has one as a field, element or variant member
(`HoldsAtomByValue`, through `ShapeOf`). `Atom` is the one std type whose own bytes are written through a `&` of it;
`Vol` writes take `&mut self`, and the locks write through a handle into other memory. What a pointer in the pointee
points at is other memory and never counts. `ATOM` is a precompiled common type
(`std::threading::atomic::Atom`).

**Why:** until 2026-12-05 every non-`self` `&` parameter of a function was `readonly` and no closure's was (codegen
0.5/4.2). `fun bump(a: &Atom[S32]) { a.store(5) }` was latent UB: not observable, as the atomic store kept LLVM from
using it. The two sides now share one rule.

**How to apply:** a new std type written through `&self` (a new cell) must be added to `HoldsAtomByValue`'s test,
or its `&` parameters are UB. Checked by `tests/codegen/check-fn-decls.sh` ("fn-params"). Related:
[[noalias-unsound-on-mut-params]].

---
name: generated-abi-layout-tests
description: "tests/codegen/abi_layouts.py crosses each class convention with fields, kinds of class and uses; sizes come from its own copy of each convention's rule"
updated: 2027-01-01
---

`tests/codegen/check-abi-layouts.sh` builds the programs of `abi_layouts.py`: one class per case, by its convention
(`ABIS`: default, `!conv("spp")`, `!conv("C")`, `!ffi`, transparent, a tuple), fields (`SHAPES`), kind (`KINDS`: generic,
inheriting, extending `Gen`/`Fun*`, ...) and use (`op_*`: `size_of`, writes, borrows, patterns, calls, closures,
coroutines, `Vec`, arrays, variants, swaps, drops, ...). Every convention, kind and use meet; the fields are chosen so
that each meets every one of those at least once. Fields read back, guards beside the storage, sizes and drops are all judged.

**Why:** `size_of` ignored the convention until 2027-01-01, and a `Vec` of an `!ffi` class wrote past its buffer. The
checks by hand covered one set of fields, built and read. On the compiler before that fix this one fails widely.

**How to apply:**
- A new convention in `kAbis` (llvm_abi.cpp) fails the check until it has an entry in `ABIS` and a rule in `laid_out`.
  Write the rule from the convention's definition, not from what the compiler gives.
- A new use of a whole value gets an `op_*` function, found by name.
- To look at one case: `abi_layouts.py emit <dir> <case number>`. The numbers change when a choice is added.
- `KNOWN` is for bugs not fixed yet; empty since 2027-01-01, when functors ([[user-callables-extend-closure-types]]) were.
  A fixed one fails the check until it is taken out. The cases picked depend on it, so their count moves with it.
- A class extending `Gen` is only measured: it cannot be initialised (E44). What C receives is `check-ffi-abi.sh`.

Related: [[generated-ownership-tests]], [[abi-conventions-table]], [[special-lowering-needs-matching-layout]].

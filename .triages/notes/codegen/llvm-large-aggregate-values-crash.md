---
name: llvm-large-aggregate-values-crash
description: "LLVM's backend segfaults on a whole aggregate load/store/argument of >= 65536 scalars; LowerLargeAggregates keeps 1 KB+ aggregates in memory"
updated: 2026-12-05
---

LLVM 23's SelectionDAG splits a first-class aggregate `load`/`store`/argument into one node per element and segfaults
(`SelectionDAG::ReplaceAllUsesWith` under `DAGCombiner`) at 65536 elements: `store [65535 x i8] zeroinitializer` builds,
`[65536 x i8]` crashes, at -O0 too and with an unlimited stack (reproduced with plain `llc-23`). The s++ compiler emits
arrays as SSA values (`ArrayLiteralRepeatedElementAst::Stage11_CodeGen` returns a `ConstantArray` or a `load` of the
whole array, `let` stores it, the spp ABI passes `[N x T]` by value), so `let a = [0_u8; 70000_uz]`, a non-constant
`[x; 70000_uz]`, and passing an `Arr[U8, 70000_uz]` all kill `spp build` with no message. The non-constant path also
unrolls one GEP+store per element (70000 elements = a 12 MB `.ll`).

**Why:** found in the 2026-12-01 feature-freeze bug hunt; the crash is in object emission (`spp.o` 0 bytes, `.ll` written).
**Done (2026-12-03):** `codegen::LowerLargeAggregates` (`sources/spp/codegen/llvm_passes/llvm_pass_large_aggregates.cpp`)
runs on each module after verification and keeps every aggregate of 1 KB or more (65536 scalars is 64 KB at least) in
memory: a function passing or returning one takes it `byval` and returns it through an out-pointer added last (each
call rewritten through a stack slot; `!ffi` functions keep the C ABI); a large `phi` (a `case` choosing an array) goes
through a slot; and a whole stored value is a `memcpy` from its load, or a `memset`/private-global `memcpy` for a
constant. The repeated-element literal loops above 16 slots (`_LargeBuild`). Codegen itself still treats arrays as
values; only the IR is rewritten.

Also fixed then: `codegen::BuildAggregate` folded an all-constant aggregate through an `insertvalue` chain, each step a
new n-element constant kept by LLVM: quadratic (an 8000-element explicit literal took 2 GB, 20000 over 5 GB). It now
builds one `ConstantArray`/`ConstantStruct`.

**How to apply:** new codegen that produces a whole aggregate value some other way (a `phi`/`select` of two arrays,
`insertvalue`) is not lowered unless it is a load, a constant or a `phi`: the pass reports anything else (a `select`,
`insertvalue`) as an ICE ("large aggregate value(s) stored that are not loaded or constant") instead of the backend
segfault. Keep such values in memory at the source, or teach the pass the shape; module code asks
`codegen::IsLargeAggregate(type, module)` (llvm_passes.hpp), the pass's own measure. `CoerceToSlot`'s element-wise
array and tuple coercions do this since 2026-12-04 (a large array in a loop, `CoerceArrayInMemory`): built as values
they were the ICE above. A literal (tuple, array, object initializer, a call fold's tuple) goes through
`codegen::BuildAggregateInMemory` since 2026-12-05: one constant when it can be, otherwise a stack slot, never an
`insertvalue` chain.
Small aggregates (under 1 KB) stay values, so the optimiser keeps them in registers. Check:
`tests/codegen/check-large-arrays.sh`.

---
name: llvm-large-aggregate-values-crash
description: "LLVM's backend segfaults on a first-class aggregate load/store/argument with >= 65536 elements; spp emits arrays as SSA values"
updated: 2026-12-01
---

LLVM 23's SelectionDAG splits a first-class aggregate `load`/`store`/argument into one node per element and segfaults
(`SelectionDAG::ReplaceAllUsesWith` under `DAGCombiner`) at 65536 elements: `store [65535 x i8] zeroinitializer` builds,
`[65536 x i8]` crashes, at -O0 too and with an unlimited stack (reproduced with plain `llc-23`). The s++ compiler emits
arrays as SSA values (`ArrayLiteralRepeatedElementAst::Stage11_CodeGen` returns a `ConstantArray` or a `load` of the
whole array, `let` stores it, the spp ABI passes `[N x T]` by value), so `let a = [0_u8; 70000_uz]`, a non-constant
`[x; 70000_uz]`, and passing an `Arr[U8, 70000_uz]` all kill `spp build` with no message. The non-constant path also
unrolls one GEP+store per element (70000 elements = a 12 MB `.ll`).

**Why:** found in the 2026-12-01 feature-freeze bug hunt; the crash is in object emission (`spp.o` 0 bytes, `.ll` written).
**How to apply:** a large aggregate must stay in memory: memcpy/memset into the destination (a constant from a private
global), a loop for a repeated non-constant element, and a pointer (byval/sret) for large values crossing a call.

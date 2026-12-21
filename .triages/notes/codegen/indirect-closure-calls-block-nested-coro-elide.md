---
name: indirect-closure-calls-block-nested-coro-elide
description: "A closure called through its { fn_ptr, env } pair inside an adapter coroutine blocked CoroElide past the outermost frame; DirectClosureCalls fixes it, sound as closure types are distinct"
updated: 2026-12-14
---

`v.iter_ref().map(f).filter(p).fold(..)` (benchmark `codegen/iter_adapters`) keeps `map`'s and `iter_ref`'s frames on
the heap (two `sppc_malloc(64)` per chain) and resumes them, and calls `f` and `p`, indirectly. Only `filter`'s frame
is elided into the caller. The blocker is the indirect closure call, not CoroElide's budget: raising
`-max-devirt-iterations` or `-inline-threshold` changes nothing. `filter` calls `p` through the `fn_ptr` it reloads
from its own elided frame, and passes `p` a pointer into that frame (the item slot). An unknown callee given an interior
pointer means the frame escapes. Every slot is then reloaded after each opaque `map` resume, including `map`'s handle,
which never reaches its `coro.begin`, so `map` is neither devirtualised nor elided. Each closure gets its own
instantiation of `map`/`filter` (distinct hashes on `F={closure}`).

**Fixed 2026-12-14:** `codegen::DirectClosureCalls` (`llvm_fn`), run on the linked module before CFI and the optimiser,
turns each call through a closure-typed value into a direct call. Both sides carry `!spp.closure` naming the
`$closure` type (`StampClosureFn` in `ClosureExpressionAst::Stage11_CodeGen`, `StampClosureCall` on the `_Indirect`
call). It runs after linking because the generic instance is often emitted in another module than the closure. A
closure type with two functions (emitted twice), or a type mismatch, stays indirect. **This is sound only because a
closure's type accepts only itself** (`AssignableCore`, `t.Symbol->IsMock()`). Before that rule,
`let mut f = <A>; f = <B>` and an untyped `case` joining two closures type-checked, and the direct call reached A
(probes printed A's result). Pinned by `TestSlotCoercions.test_invalid_closure_into_another_closures_variable`,
`..._distinct_closures_in_untyped_case`, and `closure-calls-reach-their-closure` in `tests/codegen/check-coercions.sh`.

Measured (cachegrind, A/B differing only in the call): `iter_adapters` 17.5G to 1.79G instructions, 1503 ms to 87 ms;
`closure_expression`, `gen_*`, `iter_ref`, `iter_mut` and `dyn_dispatch` unchanged to the instruction. The loop is
fused but scalar, still 2.3x C and Rust, which vectorise it. CFI is not involved: `cfi = false` + `bti = false` left
the old IR as it was.

**Why:** a coroutine adapter chain lowers to C-like code only if every level is elided, and that needs the closure
calls inside the adapters to be direct.

**How to apply:** never let a value of one closure's type hold another closure, or the direct call miscompiles; a
slot that holds several closures is typed `FunRef`/`FunMut`/`FunMov`. To repeat the IR experiment, `llvm-link-23` every `out/<target>/rel/llvm/**/*.ll` except `lto.ll`, then
`opt-23 -passes='internalize,default<O3>' -internalize-public-api-list='<mangled main::main>'`. Without the mangled
`main::main` kept public, the module has no C `main` and GlobalDCE deletes everything, which looks like "all elided".
Check `wc -l` of the output. To link, add a C stub with `__asm__("<mangled main::main>")` and `-lsppc` from
`vcs/std/ffi/sppc/<target>`. Related: [[coro-elide-safe-unsound]], [[sroa-skips-sub-byte-coro-index]].

---
name: retcon-once-split-at-pipeline-start
description: "A retcon.once ramp is split at pipeline start, bottom-up, with split ramps and continuations inlined into ramps and callers; else IPSCCP folds calls, frames spill to the heap and callers lose arg promotion"
updated: 2026-12-22
---

`GenOnce` lowers to `llvm.coro.id.retcon.once` and is split by
`SplitOnceEarlyPass` (`codegen/llvm_passes/llvm_pass_once_split.cpp`) at
`registerPipelineStartEPCallback`, at every level. Traps in LLVM 23 that shaped
it, found in the N14.16 spike and in phase 3
(`docs_wip/coroutine-lowering-redo.md`):

- **IPSCCP folds a direct call to an unsplit ramp.** The ramp's body ends in
  `coro.end` + `unreachable`, so before `CoroSplit` it never returns, and IPSCCP
  makes every call's result `undef`. Call the ramp through
  `llvm.coro.prepare.retcon(@ramp)`.
- **A split ramp keeps its `coro.id` and `coro.begin` until `CoroCleanup`.**
  Inlined into a coroutine not yet split, that coroutine has two `coro.begin`s
  and `CoroSplit` aborts. The pass deletes them right after the split.
- **Split in the CGSCC pipeline, the ramp inlines too late** for the loop
  passes (`v[i]` in a loop kept its bounds check, 23 → 30 instructions).
- **`CoroEarly` marks every `retcon.once` ramp presplit again**, so it runs
  once, before the staged split; a stage hides the ramps not ready by taking
  that attribute off them.
- **An escaped alloca always goes on the frame** (no lifetime markers:
  `SpillUtils.cpp` `computeShouldLiveOnFrame`). A ramp that holds the frames
  of other `GenOnce` calls across its `gen` (`gen &xs[i]`, a `case xs[i]@ ==
  k` condition) overflows the 32-byte buffer and heap-allocates per call unless
  those callees are inlined into it first. So ramps split bottom-up: before a
  ramp is split, the split ramps it calls and their continuations are inlined
  into it, a few rounds (an inlined ramp's continuation is
  `extractvalue(insertvalue {@cont, ...})`, which EarlyCSE does not fold:
  `CalledFn` looks through it with `FindInsertedValue`). At O1 and up,
  `PostOrderFunctionAttrsPass` runs first (it skips presplit coroutines), so a
  frame passed to `View::len` and the like is known not captured.
- **Callers need the same inlining.** Left as calls until the inliner reaches
  the caller, the caller's buffer escapes into the ramp call, and a callee
  taking the yield (`Vec::from(&[1, 2, 3])`) is no longer argument-promoted:
  its inline cost went 90 → 405 and `./project` grew 3.5%. Every function
  calling a split ramp gets the inline rounds, as the force-inlined
  subroutines they replace did.
- **`InlineFunction` ignores `noinline`.** The rounds call it directly, so
  they check the attribute themselves: a ramp marked `!std::llvm::no_inline`
  stays out of line, its frame in the caller's buffer (`gen-once-edges` in
  `check-drops.sh` reads a borrow into one).

Result against the old lowering (2026-12-22): the hot index paths
(`hsum::sum`, `hbump::bump`, `hsame::same`) have identical disassembly; rel
`./project` is +23 instructions of 6,154, dev 1.4% smaller; no rel frame is
heap-allocated in `./project` or `check-aggregate-phis`.

**Why:** Swift, the main user of `retcon.once`, does not run the stock
pipeline over a mix of switched and retcon coroutines, so none of this is
handled for a front end like ours.

**How to apply:** keep the early split whenever `GenOnce` lowers to
`retcon.once`, and keep its simplification to the ramps and the functions
calling them (running it over other code shifted register allocation in the
spike). Check a change here with heap frames (`once.alloc` in `lto.ll`), the
hot-path disassembly against the old compiler, and inline remarks
(`-pass-remarks=inline` through `llvm::cl::ParseCommandLineOptions`; spp has
no LLVM flag passthrough and no print instrumentation, and
`-filter-print-funcs` splits a name at its commas). Also run `simplifycfg` on
the continuations at -O0: they keep dead blocks holding a
`coro.suspend.retcon`.

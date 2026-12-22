---
name: retcon-once-split-at-pipeline-start
description: "A retcon.once ramp must be split before any IPO pass and called through coro.prepare.retcon; split late it breaks Gen callers and costs the hot loops"
updated: 2026-12-22
---

Three traps in LLVM 23's `llvm.coro.id.retcon.once`, found in the N14.16 spike
(`docs_wip/coroutine-lowering-redo.md`, sources in
`docs_wip/coroutine-lowering-spike/`):

- **IPSCCP folds a direct call to an unsplit ramp.** The ramp's body ends in
  `coro.end` + `unreachable`, so before `CoroSplit` it never returns, and IPSCCP
  makes every call's result `undef`; the caller folds to `unreachable`. Call
  the ramp through `llvm.coro.prepare.retcon(@ramp)` (CoroSplit rewrites it to
  a direct call once it has split the ramp).
- **A split ramp keeps its `coro.id` and `coro.begin` until `CoroCleanup`**, at
  the very end of the pipeline. If the inliner puts it into a coroutine not yet
  split (a `Gen` body that indexes, another `GenOnce`), that coroutine has two
  `coro.begin`s and `CoroSplit` aborts: "coroutine should have exactly one
  defining @llvm.coro.begin". `prepare.retcon` does not help: by then the ramp
  is split.
- **Split in the CGSCC pipeline, the ramp inlines too late** for the loop
  passes: `v[i]` in `loop i < v.len()` kept its bounds check (23 → 30
  instructions).

The fix for all three: split the `GenOnce` coroutines at pipeline start
(`registerPipelineStartEPCallback`) with only their own `presplitcoroutine`
attribute set (take it off the switched `Gen` ones and put it back), after a
SROA/EarlyCSE/SimplifyCFG of the ramps only, then delete each ramp's
`coro.id`/`coro.begin` as `CoroCleanup` would. With that, every hot indexing
function was instruction-identical to today's forced-inline lowering, and the
whole program's instruction total was equal.

**Why:** Swift, the main user of `retcon.once`, does not run the stock
pipeline over a mix of switched and retcon coroutines, so none of this is
handled for a front end like ours.

**How to apply:** keep the early split in `llvm_pass_pipeline.cpp` whenever
`GenOnce` lowers to `retcon.once`, and never run the early simplification over
other functions (it shifted register allocation in unrelated code). Also run
`simplifycfg` on the continuations at `-O0`: they keep dead blocks holding a
`coro.suspend.retcon`.

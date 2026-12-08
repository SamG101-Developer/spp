---
name: coro-elide-safe-unsound
description: "Coroutine calls carry no CoroElideSafe: it put every generator a coroutine made from one call site into one slot of its frame; rel printed 104/0 for 102/104"
updated: 2026-12-03
---

Coroutine calls are not marked `CoroElideSafe` (removed 2026-12-03; added unexplained in `83e7e950`, 2026-08-06).
The attribute is the front end's promise that the callee's frame lives no longer than the calling *coroutine*: when
a presplit coroutine calls one directly with it, `CoroSplit` makes a `.noalloc` ramp and `CoroAnnotationElide` puts
the callee's frame in an `alloca` of the caller's frame - **one slot per call site** (llvm
`lib/Transforms/Coroutines/CoroAnnotationElide.cpp`, `CoroSplit.cpp` `hasSafeElideCaller`). C++ emits it only for a
coroutine awaited on the spot. S++ lets a coroutine yield, store or return a generator it made, so two from a loop's
one call site shared the slot, and both outlived it: `maker() -> Gen[Gen[U64]]` yielding `inner(i)` twice printed
`104`, `0` in rel for `102`, `104` (dev was right).

**Why:** removing it cost nothing sound. In the probe the only frames it had kept off the heap were those two; a
function's or a coroutine's `loop v in inner(..)` and `gen with inner(..)` stay elided by `CoroElide`, which proves
the frame's lifetime itself after inlining.

**How to apply:** do not add `CoroElideSafe` back to direct calls, nor to closure or function-value calls (the doc's
6.2 proposed that). It could return only where the generator is provably dead before the calling coroutine next
suspends (consumed in place, never bound past it). Pinned by `tests/codegen/check-coroutine-frames.sh` (dev and rel).

---
name: gen-once-frame-ends-on-read
description: "A GenOnce frame finishes when its value is read; a borrowed gen drops nothing the body owns (a guard leaks), a by-value gen drops there; no scoped-resource coroutines (N14.16)"
updated: 2026-12-21
---

Reading a `GenOnce` (`let v = x.lock()`, or `x.fwd_mut()@ = ...`) resumes the frame, takes the yielded value and runs
the frame to completion there and then. Anything the frame drops then (a guard local, and before 2026-11-23 a `defer`,
which is gone) is released before the caller has used the borrow. A coroutine cannot hold a resource for the life of
the borrow it yields: `cor lock(&self) -> GenOnce[&mut T]` with an unlocking guard (then: `defer unlock`) hands out
`&mut T` with the mutex already released (checked 2026-11-15 by `trylock` from inside
the borrow's scope, which succeeded). Separately, `case v of` on a yielded `&mut T or Err` is E85 (moving a holder of
an escaping borrow).

**Since then (checked 2026-12-21):** a body yielding a borrow (`gen &x`) drops nothing it still owns at the `gen`
(`GenExpressionAst::Stage11_CodeGen`, the `Conv` path), so such a guard is now leaked rather than released early; a
by-value yield still drops at the `gen`. The fix is next-steps N14.16 (a frame the caller owns), deferred.

**Why:** SPP-STL's `Mutex::lock` was this coroutine shape until SPP-STL #56. That replaced it with owned guards, which
could outlive the mutex and cross threads. Since 2026-11-15 the locks are closure-scoped (`with_lock`,
`with_read`/`with_write`).

**How to apply:** for scoped resources (locks, temporary state), take a closure and run it between acquire and
release; don't yield a borrow from a coroutine with cleanup after the `gen`. Revisit if `GenOnce` frames ever stay
suspended until the yielded borrow's scope ends.

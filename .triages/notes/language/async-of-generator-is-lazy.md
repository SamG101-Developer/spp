---
name: async-of-generator-is-lazy
description: "async of a Gen coroutine makes the generator on the task, but its body runs at each res on the awaiting thread; GenOnce runs on the task"
updated: 2026-12-22
---

`async g()` with `g` a coroutine is sound and gives `Fut[Gen[T]]`: the task calls `g`, which only builds the frame
and parks (generators are lazy), and `.await` hands the generator over with the loans it holds (a borrowed argument
stays borrowed after the await: moving it then is E85). So **a `Gen`'s body runs at each `res`, on the awaiting
thread, not on the task** - `async walk()` then `loop x in f.await` does all of `walk`'s work in the loop. A
`GenOnce` is different: a call to one is read where it is made, so its body runs on the task and `.await` gives the
value (`async once(21)`, awaited, is 42; reprobed 2026-12-22 with the `retcon.once` lowering, dev and rel). A `GenOnce` yielding a borrow cannot be awaited past its
frame (E2). Probed 2026-12-03 (spec-probes g3a-g3g: values right, owned arguments valgrind-clean).

**Why:** it is the same as Python's `to_thread(genfn)`. Running the body on the task, a value at a time, is an async
generator (Rust's `Stream`): a separate feature, not a change to `async`.

**How to apply:** to do a generator's work off the calling thread, `async` a function that drives it (collects or
folds) rather than the generator itself. Do not "fix" `async` of a `Gen` to pre-run the body. A lint on a direct
`async` of a non-`GenOnce` coroutine was considered (function-asts-simplify 5.2) and not added.

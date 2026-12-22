---
name: gen-once-frame-lifetime
description: "A GenOnce frame lives in the caller: a by-value yield finishes it at the statement's end, a borrowed one at the end of the scope holding the borrow; scoped-resource coroutines work"
updated: 2026-12-22
---

A `GenOnce` is a `retcon.once` coroutine whose frame is in the caller's stack (N14.16, done 2026-12-22). An
auto-resumed call (`let v = x.lock()`, `x.fwd_mut()@ = ...`) is a hidden `let mut $once.<uid> = <call>` read by
`$once.<uid>.res()`, and the frame finishes, running what the body has after its `gen` and dropping what it still
owns, when that hidden binding ends:

- **By value** (`gen self.v.clone()`): at the end of the statement that read it, like any temporary.
- **Borrowed** (`gen &self.v`, `gen &local`): when the scope holding the borrow ends ("frame holds loans",
  `TemporaryRegion::End` skips a frame whose yield is still borrowed). On a `ret`, `exit` or `?` out of that scope it
  finishes on the way out. A borrow into a local of the body stays valid until then.

So a coroutine can hold a resource for the life of the borrow it yields: `cor lock(&self) -> GenOnce[&mut T]` with
an unlocking guard local hands out `&mut T` with the lock held, and releases it at the end of the caller's scope, not
at the borrow's last use. `case v of` over a yielded `&mut T or Err` builds (E85 until 2026-11-30, reprobed
2026-12-22).

**Why:** until 2026-12-22 a `GenOnce` was lowered as a subroutine run to completion on the read: a by-value body
dropped its locals there, and a borrowed one dropped none of them (a guard leaked; before 2026-12-21 it was released
before the borrow was used). SPP-STL moved its locks to closures (`with_lock`, `with_read`/`with_write`, SPP-STL
#56 and 2026-11-15) for that reason; they can stay.

**How to apply:** a coroutine yielding a borrow may clean up after its `gen`. To release early, put the read in an
inner block. `check-drops.sh` `gen-once-drops` and `gen-once-edges` check the drop points in dev and rel. Lowering:
[[retcon-once-split-at-pipeline-start]]; borrow rules: [[temporary-regions-release-loans]].

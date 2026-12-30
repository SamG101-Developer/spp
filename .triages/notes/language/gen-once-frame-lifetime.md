---
name: gen-once-frame-lifetime
description: "A GenOnce frame lives in the caller: a by-value yield finishes it at the statement's end, a borrowed one at the end of the scope holding the borrow; scoped-resource coroutines work"
updated: 2026-12-27
---

A `GenOnce` is a `retcon.once` coroutine whose frame is in the caller's stack (N14.16, done 2026-12-22). An
auto-resumed call (`let v = x.lock()`, `x.fwd_mut()@ = ...`) is a hidden `let mut $once.<uid> = <call>` read by
`$once.<uid>.res()`, and the frame finishes, dropping what the body still owns, when that hidden binding ends. What
is written after a `gen` is never run: `gen` leaves the body at codegen (`EmitOnceYield`, then `EmitReturn`) and
`InnerScopeExpressionAst` skips the rest of the block, though analysis (`kCoroutine`) raises no E28 for it. The frame
finishes:

- **By value** (`gen self.v.clone()`): at the end of the statement that read it, like any temporary.
- **Borrowed** (`gen &self.v`, `gen &local`): when the scope holding the borrow ends ("frame holds loans",
  `TemporaryRegion::End` skips a frame whose yield is still borrowed). On a `ret`, `exit` or `?` out of that scope it
  finishes on the way out. A borrow into a local of the body stays valid until then.

Where the frame is declared (`_MakeOnceFrame`): with the statement's temporaries (`Scope::TemporaryHome`), except a
frame yielding a borrow made for the value assigned to a borrow binding, which is declared in that binding's scope
(`CompilerMetaData::FrameHome`, set with `AssignmentTargetType`, cleared with it). So `a = v[mut i]` in a branch, with
`a` outside it, keeps the frame (and the forward frame under it) to `a`'s scope's end. A `let` sets no home: whether
its binding is a borrow is known only after its value is, and lifting a receiver's frame past a pattern binding
(`let n = case r of { is Fail(e) { e.id() } }`) outlives what it borrows (E76). So `let r = case c { v[mut 0] } ...`
with the read in a branch is still E76.
Round a loop, a frame homed outside it (`a = view(i)` with `a` outside) is not in the head's join: it is declared
after the loop reads its outer symbols, so nothing drops it on the back edge. Each run of the call reuses the
call's frame record and buffer, so `EmitOnceCall` finishes the frame the last run left before the ramp, and the record
is its own drop flag: its continuation is null from the function's entry and after a finish (`EmitOnceFinish`).
Before 2026-12-23 every iteration's frame but the last leaked. A closure body and a parameter default clear the
target: neither is the value assigned. A default makes no frame where it is written
(`CompilerMetaData::DefaultValueScope`): each call taking it makes its own at the memory check, in the caller. So each
call's default is analysed afresh from the written `DefaultVal` (`overload_resolution`): a clone of the analysed
one shares what a forwarded read or `x[i]` maps to (their `Clone()` copies the pointer), and with it the first
caller's frame (an ICE before 2026-12-24). The
`async f(&v[0])` prelude block is an operand scope (`InnerScopeExpressionAst::IsOperand`), so its frames belong to the
statement holding the future.

So a coroutine can hold a resource for the life of the borrow it yields: `cor lock(&self) -> GenOnce[&mut T]` with
an unlocking guard local hands out `&mut T` with the lock held, and releases it at the end of the caller's scope, not
at the borrow's last use. `case v of` over a yielded `&mut T or Err` builds (E85 until 2026-11-30, reprobed
2026-12-22).

**Why:** until 2026-12-22 a `GenOnce` was lowered as a subroutine run to completion on the read: a by-value body
dropped its locals there, and a borrowed one dropped none of them (a guard leaked; before 2026-12-21 it was released
before the borrow was used). SPP-STL moved its locks to closures (`with_lock`, `with_read`/`with_write`, SPP-STL
#56 and 2026-11-15) for that reason; they can stay.

**How to apply:** a coroutine yielding a borrow cleans up through its locals' drops (a guard local), never through
statements after its `gen`, which do not run (`gen &mut self.v` then `self.unlock()` never unlocks). To release early,
put the read in an inner block. `check-drops.sh` `gen-once-drops`, `gen-once-edges` and `gen-once-reassigned` check
the drop points in dev and rel. Lowering: [[retcon-once-split-at-pipeline-start]]; borrow rules:
[[temporary-regions-release-loans]].

---
name: unnamed-generator-pins
description: "A generator or future with no name holds its borrows through PinnedBy: held by the call it is given to, carried to the holder of a value that can hold them"
updated: 2026-12-24
---

A coroutine or `async` call pins its borrowed arguments on the name it is bound to (the `pin` lambda in
`FunctionCallArgumentGroupAst::CheckMemoryFor`). One with no name, given straight to a call, used to hold nothing:
`h(&mut x, g(&mut x))` and `let c = id(g(&mut x))` then `h(&mut x, &mut c)` compiled, and `noalias` on the `&mut`
parameter (S5.5) let LLVM drop the generator's write (11 in dev, 10 in rel). `PinnedBy` reads what such a value holds
off its expression: a call's borrowed arguments when `MakesHolder()`, and recursively what its by-value arguments
hold, kept only if the value's type `CanHoldBorrows()`. The call holds them beside its other arguments' borrows; a
call making a value that can hold them hands them to its holder.

**Traps:**
- An index (`v[mut i]`) is a coroutine call, a `GenOnce` resumed where it is made (`_ResolvedCall::AutoResumes`). Its value
  is the yield, not a generator: `MakesHolder()` is false for it. Counting it pinned `out[mut i]` inside
  `NonNull[T]::from_mut(out[mut i]).write(..)` in std (`T` unbound, so `CanHoldBorrows`), failing every compile.
- `async f(..)`'s `UnaryExpressionAst::Expr` is the operand as written, never analysed (it is analysed as lowered,
  `Fut[T]::spawn(|| f(..))`): read only its borrowed arguments' places, never infer types under it.

**How to apply:** a new way to make a value holding borrows (another coroutine-like call form) must answer through
`MakesHolder()` or `PinnedBy`. Tests: `test_mem_escaping_borrows.cpp`, `*unnamed_generator*`, `*unnamed_future*`.
Related: [[resume-ends-mut-yields]], [[gen-once-frame-lifetime]].

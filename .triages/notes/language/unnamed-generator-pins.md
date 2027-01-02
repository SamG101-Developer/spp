---
name: unnamed-generator-pins
description: "A generator, future or closure with no name lends to a hidden holder while its argument is checked (HeldValue::Given); an index's frame is not one"
updated: 2027-01-02
---

A coroutine or `async` call pins its borrowed arguments on the name it is bound to (`call_loans::CallLoans::Pin`). One with no name, given straight to a call (`h(&mut x, g(&mut x))`,
`let c = id(g(&mut x))`), has a hidden holder of its own while its argument is checked (`memory_state::HeldValue::Given`), made only if
its type `CanHoldBorrows()`. The call holds those loans beside its other arguments' borrows, then hands them on
([[calls-hand-on-what-they-are-given]]). Until 2027-01-01 `PinnedBy` read them off the expression instead; it is gone, with
`MakesHolder` and `CarriesBorrows`.

**Trap:** an index (`v[mut i]`) is a coroutine call, a `GenOnce` resumed where it is made (`ResolvedCall::AutoResumes`). Its value is
the yield, a borrow, not something holding one. Counting its frame as held breaks std (`T` unbound, so `CanHoldBorrows`) in
every compile.

**Why:** unheld, such calls compiled, and `noalias` on the `&mut` parameter (S5.5) let LLVM drop the generator's write (11 in dev, 10 in
rel).

**How to apply:** a new way to make a value holding borrows lends to `meta.Value->Holder` as it is checked; nothing has to recognise its
shape. Tests: `test_mem_escaping_borrows.cpp`, `*unnamed_generator*`, `*unnamed_future*`. Related: [[resume-ends-mut-yields]],
[[gen-once-frame-lifetime]].

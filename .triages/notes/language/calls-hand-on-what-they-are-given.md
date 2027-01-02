---
name: calls-hand-on-what-they-are-given
description: "What a call's arguments borrow is then held by its result and by whatever it can write through a &mut argument; a lent temporary that may be kept becomes a hidden $kept let"
updated: 2027-01-02
---

`call_loans::CallLoans` has the borrow rules of a call; `FunctionCallArgumentGroupAst::CheckMemoryFor` walks the arguments and tells it
what each one does (`HoldNamed`, `Borrow`, `Pin`, `MayFill`, `TakeFrom`). It collects the loans each argument holds *as a value* (`_Given`)
and, once every argument is checked, `HandOn` gives them (`loan_utils::KeepLoan`) to what may keep one: the holder of the call's result, and the root of each `&mut`
argument whose type can hold a borrow, with whatever that borrows mutably (`WrittenThrough`). So `v.append(|..caps &a|)` makes `v` hold
`a`: E76 if `a` ends first, E85 to move `a` or return `v`. No signature is read for which argument goes where: any may.

- **The way is not the value.** What an argument is reached by (a `$once` frame, a borrow binding) is not what it holds: `LoansOfValue`
  skips those, and an argument never gives to what it reaches itself. Without both, `out[mut j][mut i]@ = e` in a template overlapped
  itself (E20).
- **A value made in the argument** (`f(mk(&x))`, a closure) lends to a hidden holder of its own (`HeldValue::Given`). A spread that is
  no place (`..g()`) has its `let` for that, which is only there once its first element is checked: typing it before segfaults.
- **Temporaries.** `_KeepTemporaries` names one lent to a coroutine (`let $kept.N = mk()`, made by `expr_utils::BindHidden` as every hidden `let` is, lowered on the argument), so it has loans and lasts as long as they do ([[temporary-regions-release-loans]]). `let x = mk()[0_uz]` too.
- **Results of `.res()` and `.await`** are `mem_utils::HoldYield` and `EndFuture`: what comes out holds what the generator or future did,
  if its type `CanHoldBorrows()`. `await` asked "is it a generator" until 2027-01-02, so an awaited closure forgot its borrows (bug 174).
- **Moving a holder in** (`run_all(fs)`, `fs.iter_mov()`) is fine since 2027-01-02: the call hands its loans on and the holder is left with
  none. Three things had to carry loans first, which the old E85 hid: a class *extending* a generator (`Iterator`) can hold borrows
  (`CanHoldBorrowsRec`), a value yielded by value holds what its generator does (`res`), and a `let` off a narrowed view takes its
  owner's (`PassLoans`).
- **Gained, not inconsistent.** A loan a `&mut` argument gains in one branch or a loop is simply held after it (`Loan::Gained`); marked
  `Maybe`, every later use of the container was E9.
- **Not into a thread.** A function type hides what its value captured, so `FunMov` passes `ThreadSafe` even holding a borrow; the old E85
  was all that stopped `spawn(e)`. A call whose function or block asks for `ThreadSafe` (`MayReachAThread`) still refuses a value that
  holds loans. A plain function taking a `FunMov` and spawning it is not caught (open bug 172).
- **Left refused:** `v.append(yields(&ps[i]))`, `yields` a coroutine, in a loop with `v` outside it is E76, as the yield may point into its frame (open bug 171).

**Why:** before 2027-01-01 only the result's holder was told, so a borrow kept in a `&mut` argument dangled, and a temporary lent to a kept
generator was dropped at its statement's end.

**How to apply:** tests `test_mem_kept_borrows.cpp` and the `temporaries` group of `check-functors.sh`. Related:
[[loans-through-holders]], [[values-hold-their-loans]], [[unnamed-generator-pins]].

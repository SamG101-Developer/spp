---
name: user-callables-extend-closure-types
description: "A user type extending FunMov/FunMut/FunRef is unsound today: it inherits the closure Drop (and FunRef's Copy), and call_mut takes its arguments as one tuple, which cannot hold borrows"
updated: 2027-01-01
---

`FunMov`/`FunMut`/`FunRef` are both what a closure value is (the compiler types closures as them,
`closure_expression_ast.cpp`) and what makes `x(..)` callable. A sup block applies to every subtype, so a user class
extending `FunMut` gets `FunMov`'s closure-environment `drop` (a class with its own destructor: moving a field out,
`take_output(self)`, ICEs "destroyed with a part missing"; a call-bound `[T]` block left `drop[Args=(T)]` undefined at
link), and extending `FunRef` makes it `Copy`. Its `call_*` method also receives the call's arguments as one tuple
(`args: Tup[Ts]`): a tuple holding a borrow is E2, so a user callable cannot take `&mut` arguments (loading through
`ar(a, b)` would read into copies). Until 2026-12-01 the `(&mut S32,)` spelling escaped E2 (the parser built `Tup` unmarked
as written) and such a callable miscompiled; both tests are in `test_ast_function_prototype` / `test_msc_first_class_functions`. Calls through a call-bound pack (`sup [..Ts] A ext FunMut[Tup[Ts], R]`) also do not
infer `Ts` yet (E1 `Tup[Ts, Ts]`).

Seen at run time 2027-01-01 (`check-abi-layouts.sh`, its `KNOWN`): calling such a value (`x(9_s32)`) goes through a code
pointer nothing sets, and dropping one that owns something runs the closure `drop` on an environment pointer nothing sets.
Both stop with SIGSEGV or the CFI check, and neither is refused at compile time.

**Why:** found porting SerEx's `ar(a, b)` to `std::serial` (2026-12-01); the archive uses head/tail `transfer` instead.

**How to apply:** do not extend `Fun*` from user types (std included) until callables are designed: interface classes
for calling (`Call*`, holding `call_*`) that `Fun*` extend and keep `Drop`/`Copy` on, with `call_*` taking parameters,
not a tuple. Related: [[borrow-not-a-generic-argument]], [[closure-copied-capture-is-fun-mov]].

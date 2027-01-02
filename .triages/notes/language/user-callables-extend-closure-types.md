---
name: user-callables-extend-closure-types
description: "A class extending FunMov/FunMut/FunRef is a functor: f(x) is f.call_ref(x), it drops and is laid out as a plain class; it meets a Fun* constraint but is not a Fun* value"
updated: 2027-01-02
---

A user class extending `FunRef`/`FunMut`/`FunMov` is a functor (`fn_values::IsFunctor`: a class that is not itself a
`Fun*` type, a mock, or an unbound generic). Maintainer's intent, 2027-01-01: that is what extending them is for.

- **Calls.** `f(x)` resolves as the method call `f.call_ref(x)` (`call_mut`, `call_mov`), by the function type it is
  called through (`RetrieveAllOverloads`): a constraint `F: FunMov[..]` calls `call_mov`, whose inherited default forwards
  to `call_mut`, then `call_ref`. So overloads, borrows, moves and `async` are a method's. A closure stays an indirect
  call through its `{ fn, env }` pair.
- **Parameters.** `call_*` take ordinary parameters. The base is `fun call_ref(&self, ..args: Ts)` over
  `FunRef[Tup[Ts], Out]`, and `SameSignature` lets one parameter per element override a closed pack. Needs the std whose
  `function.spp` declares it so; with the older `args: Args`, `f(x)` is a type mismatch for a functor.
- **Return.** Through a constraint promising a wider type (`Opt[U]` for a `Some[U]`), the call is typed and widened to it
  (`_WidenToPromised`), as a closure's is.
- **Drop and layout.** `FindDropOverloadInfo` skips `FunMov::drop` (it frees a closure's environment) for a functor, and
  no pointer pair is added to its fields. Only a class extending a generator has a hidden field (`GenHandleCountOf`).

- **Not a `Fun*` value (maintainer's decision, 2027-01-02).** `Adds ext FunRef[..]` meets the constraint `F: FunRef[..]`, but is no more
  of the type `FunRef[..]` than any class is of its supertype, so it is refused there (E51, E1). Take one by constraint, where `&F`
  lends and `F` moves, or hold one in a closure (`|x: S32 caps &f| -> S32 { ret f(x) }`), or as a `&dyn FunRef[..]`, called by
  `f.call_ref(x)`. A conversion (`&f`, `&mut f` or `f` made into a `Fun*` pair) was built and removed the same day: `&x` going
  into a parameter with no `&` is said nowhere else, and generics already separate how a value is called from who owns it.

**Left:** it is not `Copy` by extending `FunRef`. `v[0_uz](x)` parses as a call of `v` with a generic argument; write `(v[0_uz])(x)`. A
call-bound pack (`sup [..Ts] A ext FunMut[Tup[Ts], R]`) is inferred, but takes no borrow ([[borrow-not-a-generic-argument]]).

**Why:** before, such a class was taken for a closure: calling it jumped through a pointer nothing set, and dropping it
freed an environment nothing set.

**How to apply:** ask `IsFunctor` before treating a type with a `FindFnSup` as a closure, on the class, not its borrow
(`IsTypeFunction` is false for a `&FunRef`). Test: `check-functors.sh`. Related: [[closure-copied-capture-is-fun-mov]].

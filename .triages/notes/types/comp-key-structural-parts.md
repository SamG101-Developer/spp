---
name: comp-key-structural-parts
description: A comp value without a structural CompKey part is Opaque, keyed by how it is built and what its names mean (KeyWalk), never its text; substituted by reading its recorded ast, and a closed call is its value from analysis on, an object its type and every attribute
updated: 2027-01-01
---

`RawCompKey` (`sources/spp/analyse/scopes/scope_comp_keys.cpp`) gives a comp value a structural key only for the shapes it knows:
a literal (`Part::Value`), a parameter (`Param`), a pack's list (`Pack`), an operation (`Op`), a constant named through
a type (`Member`), a tuple (`Tuple`), an array (`Array`) and an object
(`Object`). A repeated array whose count is a value is keyed as its copies, so `[1_u64; 2_uz]` and `[1_u64, 1_u64]`
are one value. Anything else falls through to `RecordedOpaque`, so it
is `Part::Opaque`. That is calls in a template (`f(n)`), a repeated array whose count is a parameter, and an object of a
type still open (`T()`).

An object (since 2026-12-25) is its type and **every** attribute's value in declared order, so `Foo(a=1)` and
`Foo(a=1, b=<its default>)` are one value (the maintainer's decision), whatever the order written:
- its type arguments, order and defaults are only known once it is analysed, so `ObjectCompKey` analyses a copy
  (`comp_generics::AnalyseKeyed`), from `kPreAnalyseSemantics` on. One keyed sooner is `Opaque` with `IsUnread`, as a closed call is;
- `U32()` and `Bool()` key as the literal zero (`comp_time_intrinsics::ZeroKeyOf`), which zero filling makes them;
- `k.b` on one is that attribute's value, which also covers what an `..k` supplies;
- one whose class names it (`cls A { w: W[A()] }`) has no end, so is `Opaque` inside itself; that gives E109;
- one read back by `CompAstOf` is not `IsWritten`, so its attributes are placed by `AttrIndex` and their visibility is
  not checked: a private default must not raise E83 where the value is only passed on.

An `Opaque` key:
- is a flat list of words (`CompKey::Words`), built by `KeyWalk` beside `RawCompKey`, over `expr_parts::PartVisitor`:
  each node's kind and details, and each name as what it means, so `far(k)` and `m::far(k)` are one value and `x::h()`
  in two modules is two. Comp parameters and literals are `Kids`, types are `Types`. By its text, two modules' values
  were one, silently, and an array was read past its end (open-bugs #153, #154);
- is substituted by reading its recorded ast with the bindings and keying that again (`Scope::SubstituteOpaque`);
- that is a call naming nothing open is its value (`comp_generics::EvaluateKeyed`), but only from analysis on, as a call
  resolves through attached sups and analysed bodies. One keyed sooner has `TypeKey::HasUnevaluated`, and is settled
  where it is read (`SettledTypeId`, in `Scope::TypeIdOf`), not by each holder;
- naming nothing open, is the same value wherever its ast goes: `CompAstOf` gives clones of a node of its own
  (`OpaqueNodes`), and a clone keys as the identity it was read back from, evaluated where it was written
  (`ReadBackKey`). Looked up again in a block of `std` a type was carried into, its functions are not there (E26,
  open-bugs #104);
- never binds a pattern's parameter;
- keys each part that always runs as its value, so `add(k, 1_u32 + 2_u32)` is `add(k, 3_u32)` (#156).

Keying a closed call evaluates it, so what may not run is described instead: a block, a `case`, a loop or a closure in an opaque
value, and the right of an `and` or `or` whose left is open. That last rule is in one place, `comp_generics::ConditionId`, for
`RawCompKey` and `RewriteCompId` both: `k != 0 and div(4, k) > 1` is `false` once `k` is 0, with nothing divided (#160).
`HasUnread` leaves that right side out (`CompKey::IsCondition`), or the type would never settle. Do not evaluate it in a
`try` instead: a caught error can leave a function's body failed, hiding a mistake in it.

An `and` or `or` whose left has an `is` is keyed whole (`BindsNames`): its right may use what the `is` binds (#160). An operator on
values that are no numbers (`P(x=1) + P(x=2)`) is evaluated by `FoldOrOp` (`comp_generics::EvaluateOperation`). `Scope::FoldedCompAstOf`
is the one way to ask for a value's result; it raises the error of a closed value that has none.

A value does not say the type of a variant it is in: `None` is one key as an `Opt[U32]`, an `Opt[Bool]` or itself, so that `A[None]`
is one type however it is written. What is *asked* of it depends on the type, so the type goes with it (#162, 2027-01-01):
- in an expression, `ReadExpr` replaces a name by a `HeldValueAst` (the value and its type) where the value does not say it
  (`comp_generics::HeldAs`). It is transparent to keys; `Unparenthesised` does not look through it.
- in an `Opaque` key, a part is followed by what it is held as (`KeyWalk::_MarkHeld`), or `f(nu, j)` and `f(nb, j)` are one.
A new way to put a value in place of a name must do the first; a value in a symbol needs neither, as the symbol has the type.
A `!zero_type` named as a value (`None`) keys as its object, before it is analysed too.

A call already being evaluated stays `Opaque` when it is keyed again inside that (`EvaluateKeyed`'s `evaluating` set). A type can need
it there: with `f() -> A[f(1)]` and `f(k)`, choosing the overload of `f(1)` reads `A[f(1)]`. By then the argument is analysed, so
`GenericArgumentAst::AnalyseCompValInPlace` evaluates it itself. Left out, it was an internal error ("no fact was recorded").

A literal that is no number or bool (a char or string, or a number its type cannot hold) is `Part::Literal`: a value, so a
constant holding one keys as it (`Own::aa` is `'p'`). As `Opaque` it stayed a constant of its class, whose type was a
false E109 (open-bugs #78). `RecordedLiteral` keys it by what it decodes to, so `'A'` and `'\x41'` are one identity; one
that is no value stays as written. It must agree with the literal's own `Equals`, which no longer decides it.

**Why:** a spelling is not a value, and the type system compares comp arguments by key.

**How to apply:** after a change to keying or evaluation, run the suites `*Comp*`, `*Cmp*`, `*Generic*`, `*OnQuery*`, `TestOverload*` and
`FunctionTypeRunsAFunction`; the last was missed once (2027-01-01) and only CI caught it. A new comp-value shape that must unify, substitute or compare by value needs a part in all of
`CompKey::Part` plus an `Of*` constructor, `RawCompKey`, the comp `Unify` (`substitution_unify.cpp`), `RewriteCompId`,
`CompAstOf` and `IsValueCompId`. Copy `Part::Array`, which shares the tuple's case labels. A shape
`expr_parts::AnyCompPart` doesn't walk is also invisible to `DoesTypeNameAGnParam` (E65 on the `sup`) and to
stamping, and two values differing only there are one key. So a new expression node or member goes in
`PartWalk::Parts`, with `Marks` for what its parts do not say (a `mut`, an operator), and gets a snippet in
`test_parse.cpp`: `KeyProblems` swaps its tokens and fails if the key stays the same.

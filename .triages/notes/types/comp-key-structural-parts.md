---
name: comp-key-structural-parts
description: A comp value without a structural CompKey part is Opaque, keyed by its spelling plus what that names; substituted by reading its recorded ast, and a closed call is its value from stage 7 on
updated: 2026-12-25
---

`RawCompKey` (`sources/spp/analyse/scopes/scope.cpp`) gives a comp value a structural key only for the shapes it knows:
a literal (`Part::Value`), a parameter (`Param`), a pack's list (`Pack`), an operation (`Op`), a constant named through
a type (`Member`), a tuple (`Tuple`) and an array (`Array`). A repeated array whose count is a value is keyed as its
copies, so `[1_u64; 2_uz]` and `[1_u64, 1_u64]` are one value. Anything else falls through to `RecordedOpaque`, so it
is `Part::Opaque`. That is objects (`Some(val=n)`), calls in a template (`f(n)`) and a repeated array whose count is a parameter.

An `Opaque` key:
- is its spelling **and what that names** (2026-12-25): each comp parameter (`Kids`), type (`Types`) and function (its
  full name, in `Text`). By spelling alone, `own(k)` was one value for every `k`, so a wrong argument type compiled;
  it counted as closed, so was folded while open; and it was never substituted (open-bugs #73-#76, one cause);
- is substituted by reading its recorded ast with the bindings and keying that again (`Scope::SubstituteOpaque`);
- that is a call naming nothing open is its value (`comp_generics::EvaluateKeyed`), but only from stage 7 on, as a call
  resolves through attached sups and analysed bodies. One keyed sooner has `TypeKey::HasUnevaluated`, and is settled
  where it is read (`SettledTypeId`, in `Scope::TypeIdOf`), not by each holder;
- still never binds a pattern's parameter, so a `sup [cmp n] A[Some(val=n)]` never matches (E26 on its methods);
- doesn't normalise literals, so `Some(val=1_u64)` and `Some(val=0x1_u64)` are two types.

A literal that is opaque itself (a char or string, or a float its type cannot hold) is the exception: `RecordedOpaque`
keys it to the first recorded literal its AST `Equals`, so `'A'` and `'\x41'` are one identity (`OpaqueIdentities`).
A literal's comp identity is therefore its `Equals`: changing one changes the other. Literals nested in an opaque
object are still compared by the object's spelling.

Before 2026-11-22 arrays were `Opaque` too, which is how all three were found. Objects are written up in
`../../docs_open/comp-object-keys.md`, with the design questions still open.

**Why:** a spelling is not a value, and the type system compares comp arguments by key.

**How to apply:** a new comp-value shape that must unify, substitute or compare by value needs a part in all of
`CompKey::Part` plus an `Of*` constructor, `RawCompKey`, the comp `Unify` (`substitution_unify.cpp`), `RewriteCompId`,
`CompAstOf` and `IsValueCompId`. Copy `Part::Array`, which shares the tuple's case labels. A shape
`type_predicates::AnyCompPart` doesn't walk is also invisible to `DoesTypeNameAGnParam` (E65 on the `sup`) and to
stamping.

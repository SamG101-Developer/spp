---
name: function-types-are-asked-for
description: A function's parameter and return types are worked out by QueryTypes; a sup block's instance may copy its methods' scopes first
updated: 2026-12-30
---

`FunctionPrototypeAst::QueryTypes` works out the types a signature is written with, and declares the parameters in the
function's scope. It is asked where two signatures are compared (`fn_signatures::SigTermsOf`), before an instance of the
function is made (`FindOrMakeFnInstance`, through `QuerySignature`), and by `QuerySignature` itself. The rest of the signature
(`SettleSignature`: conflicting overloads, `Self` read in, `Void` parameters gone, a builtin's body) is only worked out by
`SupPrototypeExtensionAst::QuerySignature`, from a call, an instance being made, or the `$` block's own analysis.

**Why:** making an instance of a `sup` block copies its methods' scopes, which can be before their parameters are declared.
Asking for every method's types there is wrong: a method's type can name a value whose working out calls another method
of the same block (`fun z(&self, o: &Bx[T, big()])`, with `big` calling `b.k()`), so a valid program fails.

No value is worked out while the types are (`comp_generics::HoldValuesBack`): `cmp fun f(b: Box[U32, f()])` evaluates a call
that chooses between `f`'s own overloads, so it came back to `f` with its parameters half declared (a crash for a method,
a type left pending for good for a function). The hold is the running part's own (`on_demand::Running::HoldsValues`):
what it asks for, such as a class's attributes, does work values out, or whether those compile would depend on who read them
first. `SettleSignature` (`Type.Analyse`) works the values out, once the types are done.

**How to apply:** a function's instance takes its parameters' symbols from the function's own scope
(`CreateGnFnScope`'s `declared_in`), not from the block instance's copy of it. Anything new that reads a parameter's symbol
or a resolved parameter type off a prototype asks first. A call's candidates are asked for
their signatures as they are found (`OverloadSolver`'s constructor), before `ExpectedArgTypes` reads a parameter: a value in
a type not analysed yet is otherwise evaluated in the reader's scope (E26 for a function declared beside it).

The site given to `DeclPart::Query` has to outlive the part, as an error names it: a `sup` header replaces the block's `Name`,
so `QueryHeader` keeps the old one while it runs (it was a "pure virtual method called" abort).

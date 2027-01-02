---
name: defaults-are-asked-constraints-are-not
description: Solving a type's arguments asks for its parameters' defaults, never for their constraints
updated: 2026-12-29
---

A generic parameter's default is worked out when a use leaves the argument out (`GenericParameterAst::QueryDefault`), and one
that needs itself is E3. `GenericSolver::_ReadConstraints` reads constraints by name and does not ask for them
(`QueryHeader`).

**Why:** classes can name each other in their constraints, and a constraint can name a class whose default leads back to
it (`cls Mb[Q: Foo]`, `cls Ma[T = Mb[I]]`, `cls Foo[D = Ma]`). Asking for constraints in a solve made that valid program an
error. Checking a constraint can also come back to itself, which `CheckingArgs` stops.

**How to apply:** ask for a comp parameter's header where its type is read, but never for a type parameter's from a
solve. Anything that works out a comp default takes an `InstantiationDepth`: it can come back to itself without naming a
type, which is the only other place the limit is checked.

What *checks* an argument, or reads what a generic parameter is known to be, does ask: read a symbol's constraints with
`TypeSymbol::Constraints()` / `VariableSymbol::Constraints()`, never the `TypeConstraints` field. Checks only run once
super scopes are attached, and defaults are resolved as an early stage
(`kLoadSupScopes`), never as analysis would, so a check cannot come back to a running default.

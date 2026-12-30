---
name: abstract-generic-arguments
description: "E45/E133 are judged at value positions (variable, attribute, parameter, return, object initializer, call return), never per type name; a type naming but not holding an abstract type is fine; &A stays E45"
updated: 2026-12-30
---

A value of an abstract type, or of a "dyn" one, cannot exist, so E45 (abstract) and E133 (unsized `dyn`) are checked
where a value is held, on the whole written type, by `common_errors::RequireNotAbstractByValue` and
`RequireNoDynByValue`:
- a `let`'s type (`LetStatementInitializedAst`, `LetStatementUninitializedAst` unless `DeclaresParameter`);
- a class attribute (abstract: as written, so an instance's `t: T` is skipped; `dyn`: as substituted, so naming
  `Box[dyn W]` with `v: T` is still E133);
- a parameter and the return (`FunctionPrototypeAst::Analyse`, also `FunctionParameterAst` for closures), a closure's
  return. The parameter's own check runs with a function's signature (`SettleSignature`) too, but does not catch an abstract type there: the
  prototype's own, in analysis, is not a duplicate (dropping it failed 4 `TestAbstract` tests, 2026-12-03);
- an object initializer, and a call's chosen overload (return, and for `dyn` its by-value parameters and `size_of`):
  these judge substituted types too (`judge_substituted`), so `T()` or `make[A]()` with `T = A` is E45.

A type *written* with a generic parameter or `Self` is skipped at the first group of positions: the template's `T` and
an instance's binding of it are spelled the same, and whoever binds it is judged instead. The helpers take the analysed
type to resolve, and the written one (`DeclaredType::Written`) to decide this: an unanalysed type may not resolve.

So `B[A]`, `Opt[B[A]]`, `B[A]::new()`, `Single[dyn A]`, `&dyn A`, an unused `g[A]()` and `cls B[T = A]` are fine (the
last two decided 2026-12-01). `C[A]` with `t: T` held by value is E45 at the user's line. `&A` stays E45: only a value
can be borrowed. Abstract checks are made from pre-analysis on, when sups are attached.

**Why:** until 2026-12-01 both were checked on every type name (`TypeIdentifierAst::_CheckValueType`) and switched off
by context flags, `AllowAbstractType` (17 sites) and `TypeHeldIndirectly` (6). Each new context needed a flag:
`B[A]` failed in a body but passed in a parameter, and an error held deeper was reported in std (`Opt[C[A]]` at `Some`).
Both flags are gone.

**How to apply:** a new place that holds a value calls both helpers on its written type. Don't reintroduce a per-name
check or a context flag. Related: [[constraint-checks-read-for-constraints]], [[parameters-declared-through-a-mock-let]].

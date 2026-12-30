---
name: spp-method-as-value-gap
description: "`Type::method` as a value works via nested-type naming (`main::A::$M`) + per-block mock coalescing + a mock per generic-owner instance; the traps hit on the way; `Type::method()` without self used to segfault"
updated: 2026-12-22
---

**Method as a value (done 2026-09-12, nested-type approach, the user's choice):** before this, `Type::method` as a value
never compiled (E26/E1): a method's `$` mock lives in its `sup` block and was only ever named bare. The pieces:
- The static access `InferType` (type case) returns `Owner::$M` (`TypePostfixExpressionAst`), built from AST copies.
  Its code generation loads the mock constant instead of returning null.
- `TypePostfixExpressionAst::IsCompilerGeneratedType` checks the nested part, so the nested name is still treated as a mock.
- `TypeSymbol::FqName` qualifies a method mock through its owner, but only for non-generic owners. Generic ones, including
  defaulted ones like `Str[A]`, keep the bare name, because naming through `Str` walks the template, which lacks the
  instantiation's sup blocks.
- `SupPrototypeExtensionAst` registers nested `$` blocks in `NormalSupBlocks`, which used to take module-level blocks only.
  `AttachSpecificSuperScopesImpl` skips the cyclic, double and self checks for `$` blocks: bare `$New` resolves to another
  type's mock, which gave a false E59.
- `_DeduceMockClsType`: the kind condition was inverted (every method got FunRef). `self` now carries its convention,
  and `Self` is replaced by the owner.
- **Coalescing:** `ScopeManager::CoalesceMethodMock` runs after each attach and gives every same-named mock in the owner's
  other sup blocks' ext blocks to this one. `TypePostfixExpressionAst::Analyse` skips the nested-name ambiguity check for `$`
  names (it was E56). `GetFnValueName` returns the owner's class scope for a non-generic owner, so a call through a
  generic `F` gathers overloads from every sup block via `GetAllFnScopes`. `CoalesceMethodMock`'s guard must accept both
  `SupPrototypeFunctionsAst` and `SupPrototypeExtensionAst`; f448842a split it into two early returns, which disabled
  it silently and broke `spp test` (fixed 2026-09-27).
- Index and slice refuse a `$` lhs explicitly. Before this, the bare name failed to resolve, and that was what raised
  NonIndexable.

**Generic owners get a mock per instance (2026-10-01).** `TypeSymbol::NeedsDeepCopy` is true for `FnMock`, so a
cloned generic `sup` block owns its `$M`. `MakeSupInstance` re-links the copy to its cloned scope (`LinkedTypeSymbol` and
`LinkedScope`) and registers the cloned `sup $M ext FunXxx` blocks in `NormalSupBlocks` under the copy. Before this,
`Box[S32]::$Get` and `Box[Bool]::$Get` were one identity, with the function type still `FunRef[(&Box[T],), T]`.
`MatchFnValue` now reads the signature in the clone, where `T` is bound. **Do not resolve/instantiate the mock's
`FunXxx` at attach time** (`FindOrMakeTypeSymbol` there): every `FunXxx` instance has method mocks naming a bigger
`FunXxx`, so the sweep recursed into E109 on every program.

**Generic owners regressed, fixed 2026-11-06.** Three separate causes:
- `MatchFnValue` read the template prototype's generics, which include the owner's `T`, and expected to infer them
  from the target. `T` is bound in the instance, so nothing bound it and the overload was rejected (since 2398087b).
  It now seeds `inferred` with the parameters already bound in the mock's scope (`GnTypeArg`/`GnCompArg`), so the
  overload found is the instance's, `new[T=S32]`. That is the function a direct `Box[S32]::new(9)` calls; the mock's
  own copy of `new` never gets an llvm function.
- `CoerceToFnValue` returned the loaded mock constant when it found no overload. The call then jumped to null: a
  segfault at dev, silently skipped code at rel. It is now an ICE whenever `fn_values::NamesFnInto` holds.
- A mock cloned by `MakeSupInstance` was not marked for attaching on read. An instance first named in a body (after
  the sweep) never had its method mocks' `FunXxx` attached, so a typed `let` gave E1. Since 2026-12-02 every scope
  not yet attached is attached on its first read, so a clone needs no mark.
`tests/codegen/check-fn-values.sh` runs every shape; the gtests only build.

**Bound to a generic, a generic owner's mock is E26 (red, 2026-12-22).** `pick[F](f: F)` given `W[S32]::get` reads
`f: F` through the bindings (`ReadVarSymbolTypes`), where `Scope::TypeAstOf` spells the bound mock as its `FqName`,
the bare `$get`, unstamped. `pick`'s scope finds no `$get`. Stamping the id onto a copy there is not the fix: the
E26 goes away, but `let g = W[S32]::get` then `g(&a)` becomes E51/E72 (the candidate is the template's
`get[T: Copy]`). The fix is to name the mock through the owner's instance (`W[S32]::$get`), which also keeps the two
instances' `pick[F=$get]` from mangling alike. Red test:
`DISABLED_test_valid_method_as_value_on_two_instances_of_a_generic_owner_bound_to_a_generic`.

**Kinds follow `self`:** `&self` gives `FunRef`, `&mut self` gives `FunMut` and `self` gives `FunMov`. Free functions and
static methods are `FunRef`. So `Counter::add` (`&mut self`) does not fit a `FunRef[(&mut Counter, S32), Void]`, which a
free function with the same parameters does. Calling a `FunMut` needs a `mut` binding.

**Trap: shared cached FqName nodes.** Once the mock's function type named the owner (`FunRef[(&A,), Void]`), `A`'s cached
FqName node was analysed under AllowAbstractType. `cls B { a: A }` then hit `_HasAnalysed` and skipped the abstract check
(TestAbstract regression). Fix: `TypeIdentifierAst::Analyse` runs `check_abstract` on the early-return path too, so no
header change was needed. See [[spp-hasanalysed-conflation]].

**`Type::method()` without self (fixed):** `GetRequiredParams` skips `FunctionParameterSelfAst`. `ValidateArgsMatchParams`
now counts `self` as required, which gives E51/E47 instead of a segfault on `Args[0]`.

**FunMov risk (benign):** a named-function mock is stateless and `Copy`. A generic `FunMov` body is checked on the template,
so `f(f(x))` is still E5.

Related: [[spp-dollar-mock-types]], [[spp-generic-sup-cmp-and-void-params]].

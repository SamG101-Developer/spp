---
name: spp-visibility-stage-ordering
description: "Every declaration's visibility is found in one walk after `DeclareNames`, before anything reads one; symbols point at their declaration; no deferred check"
updated: 2026-12-30
---

A `!public` attribute read through a **destructuring function parameter** was reported as `private` (E83), while the
identical destructure in a function *body* compiled. Not a grammar problem and not a rule about parameters: a
same-stage ordering race. (Stage 5, now gone, worked out a class's attributes and a function's parameters.)

**The chain, then.** `FunctionPrototypeAst::Stage5_LoadSupScopes` analysed whole parameters, not only their types, and a
destructuring one
expands into `PostfixExpressionOperatorRuntimeMemberAccessAst` nodes that check attribute visibility as they are
built. `ClassAttributeAst::Stage5_LoadSupScopes` was where the symbol's `Visibility` got synced from the AST (the
symbol was created in `DeclareNames` with the *default*, private). Both in Stage5, so whether `!public` had landed came down
to which definition the walk reached first.

**The fix, since 2026-12-28 (M.2):** `AnnotationAst::ApplyAllIn` walks every module once every name is declared, and
finds what each annotation names (`ApplyBuiltin`) and the visibility it gives. A `use` of an annotation is followed as
any import is (`VariableSymbol::UseTarget`, which finds what it names when first followed, once every name is declared). It
does not check the target's visibility there, as its own `!public` need not be applied yet: analysis of the `use` does. A symbol gets `VisibilityFrom`, its declaration, when it is made, but
for a function's mock, which reads its overloads': the same walk
checks they agree (`CheckOverloadVisibility`). So a type's visibility is checked wherever it is read, once
`DeclareNames` ends. The deferred check (`_PendingVisibility`, bug 45) is gone.

**The other builtins too (M.8a.3, 2026-12-28):** the same pass sets a function's fields (virtual, abstract, ffi, ..) and a
class's markers (`!zero_type`, `!ffi`, ..), which stage 5 did before. An annotation's name and target are only checked in
analysis.

A generic parameter is never checked: bound in an instance it is its argument, which would be judged from the template's
module.

**What an `ext` block declares has its super class's visibility** (methods, `cmp` and `type` alike): `GetVisibility` reads
the super class's member of that name (`SuperScopeOverriddenIn` in `symbols.cpp`), so nothing is copied and there is no
order to get wrong. A visibility annotation there is E81, as std's `Annotation::mod` leaves out `ext_method`, `ext_type` and
`ext_constant`.

**How to apply:** verify with a matrix, not one case - public/private attribute x parameter/body position, plus the
`sup` case where private is legitimately reachable. Private must still be *rejected* through a destructured
parameter; a "fix" that only makes the error go away has removed the check.

Two-module cases live in `tests/codegen/check-visibility.sh` (gtests are one module; std has no private class). A nested type
named in a signature waits until `sup` blocks can be read, so "protected" by subtype is never asked before they are attached.

**No longer a dead end (M.8c.1, 2026-12-29):** the parameters are not analysed in stage 5 any more, but when a signature is
compared or copied; see [[function-types-are-asked-for]].

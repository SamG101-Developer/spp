---
name: no-default-unique-of-forward-declared
description: "A constructor parameter Unique<T>&& = nullptr with T only forward-declared in the .ixx: GCC accepts, clang/MSVC/clang-tidy fail (incomplete type); pass nullptr at the call"
updated: 2026-12-31
---

A default argument `decltype(TokSuffix) &&tok_suffix = nullptr` (then a `Unique<TokenAst>`, a class since deleted) on a
constructor in a module interface where `TokenAst` is only forward-declared (`ast_kind_range.ixx`) builds with GCC 16.
Clang 23 (Linux and macOS), clang-tidy and MSVC reject it: the default makes a `unique_ptr` temporary at the
declaration, instantiating its destructor there (`invalid application of 'sizeof' to an incomplete type
'spp::asts::TokenAst'`; MSVC C2027 / C2338 "can't delete an incomplete type"). Seen on `FloatLiteralAst` /
`IntegerLiteralAst` (PR CI, 2026-11-29), and again on a static factory, `CaseExpressionBranchAst::Else(body, op =
nullptr)` (CI, 2026-12-01): any function, not only a constructor.

The same family: a template's body in an `.ixx` calling a member of a type the module only forward-declares
(`info.Ast->PosStart()` in `SemanticErrorBuilder<T>::Raise`, 2026-12-02). The expression does not depend on `T`, so
it is checked where it is written; GCC only warns ("invalid use of incomplete type"), clang rejects it. Move the
member calls into a non-template function defined in a `.cpp` that imports the type
(`ErrorInformation::Capture`).

**Why:** the local build is GCC, so it does not show up until CI.

**How to apply:** no default arguments for owning pointers to forward-declared types in an `.ixx`. Do what every other
AST constructor does: take the parameter with no default and pass `nullptr` at each call. Before pushing a new
signature, `grep -rn '&& *[a-z_]* = nullptr' headers/spp --include=*.ixx` finds one; for the template case, grep a
GCC build log for `incomplete type`. To check locally, build the
module unit with `cmake-build-release-wsl-clang` (`ninja CMakeFiles/spp_lib.dir/headers/spp/asts/<x>.ixx.o`).

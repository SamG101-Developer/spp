---
name: no-default-unique-of-forward-declared
description: "A constructor parameter Unique<T>&& = nullptr with T only forward-declared in the .ixx: GCC accepts, clang/MSVC/clang-tidy fail (incomplete type); pass nullptr at the call"
updated: 2026-11-29
---

A default argument `decltype(TokSuffix) &&tok_suffix = nullptr` (a `Unique<TokenAst>`) on a constructor in a module
interface where `TokenAst` is only forward-declared (`ast_kind_range.ixx`) builds with GCC 16. Clang 23 (Linux and
macOS), clang-tidy and MSVC reject it: the default makes a `unique_ptr` temporary at the declaration, instantiating
its destructor there (`invalid application of 'sizeof' to an incomplete type 'spp::asts::TokenAst'`; MSVC C2027 /
C2338 "can't delete an incomplete type"). Seen on `FloatLiteralAst` / `IntegerLiteralAst` (PR CI, 2026-11-29).

**Why:** the local build is GCC, so it does not show up until CI.

**How to apply:** no default arguments for owning pointers to forward-declared types in an `.ixx`. Do what every other
AST constructor does: take the parameter with no default and pass `nullptr` at each call. To check locally, build the
module unit with `cmake-build-release-wsl-clang` (`ninja CMakeFiles/spp_lib.dir/headers/spp/asts/<x>.ixx.o`).

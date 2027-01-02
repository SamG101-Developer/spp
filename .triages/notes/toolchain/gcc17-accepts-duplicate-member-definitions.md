---
name: gcc17-accepts-duplicate-member-definitions
description: "GCC 17 trunk accepts a member function defined twice in a module unit; GCC 16, clang and MSVC reject it, so build with clang before pushing"
updated: 2026-12-25
---

A class exported as `extern "C++"` from a module, with one member function defined twice in an implementation unit's
`extern "C++"` block (`SPP_MOD_BEGIN`), compiles without a word on GCC 17.0.0 20261125. GCC 16, clang 23 and MSVC all
report the redefinition. `FunctionPrototypeAst::Clone` got a second body this way: the local build and every local test
passed, and all of CI failed to build (2026-12-25).

**Why:** a local GCC 17 build says nothing about whether the other compilers accept the code.

**How to apply:** when adding a member function's definition, search the file for one already there (an abstract AST has
a `Clone` that only raises). Before pushing a change to declarations or definitions, build `spp_lib` with clang too: about
10 minutes from cold, and it needs no tests.

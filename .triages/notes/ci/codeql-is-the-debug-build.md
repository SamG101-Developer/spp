---
name: codeql-is-the-debug-build
description: "CodeQL (_analysis.yaml) is CI's only Debug build (Linux GCC); the build matrix is all Release, so debug-info ICEs and SPP_DEBUG-only code surface only there"
updated: 2026-12-19
---

`_analysis.yaml` builds CodeQL with `build-type: Debug` (Linux, GCC from the toolchain PPA), so it's the only CI build that compiles with `-g`. Every `_build.yaml` lane uses the default `Release`. It runs from `pr.yaml` and `nightly.yaml`; post-merge calls `_analysis.yaml` for Sonar only.

**Why:** GCC module bugs in debug-info generation (for example, [[gcc-opaque-enum-dwarf-ice]]) break only `-g` builds, so a CodeQL-only build failure with green build lanes is usually one of these, not a CodeQL problem. It is also the only build that compiles `#if SPP_DEBUG` code (`NDEBUG` unset), such as `VALIDATE_LLVM` in `codegen/macros.hpp`: the pointer-to-reference migration (2026-12-19) left that macro on `ctx->`, and only CodeQL failed.

**How to apply:** for a CodeQL build failure, reproduce it with the local Debug GCC build (`cmake-build-debug-*`). A refactor that changes a type used in macros should build Debug locally too. Keep CodeQL on Debug: it's the Debug coverage, and no separate Debug build lane is needed.

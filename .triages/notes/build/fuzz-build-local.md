---
name: fuzz-build-local
description: "Local SPP_FUZZ tree: configure like the clang coverage tree plus -DSPP_FUZZ=ON; targets land in tests/fuzz/spp_fuzz_<name>"
updated: 2026-12-15
---

`cmake-build-fuzz-wsl-clang` is configured with the same flags as the local clang coverage tree (clang 23 with
`--gcc-toolchain=/usr/local/gcc-dev` in **both** C and CXX flags, `CMAKE_CXX_STDLIB_MODULES_JSON` pointed at gcc-dev's
`libstdc++.modules.json`, the PIC clang gtest as `GTest_DIR`) plus `-DSPP_FUZZ=ON`. libFuzzer ships with the Debian
clang 23 package (`libclang_rt.fuzzer-x86_64.a`), so nothing extra is installed. Run a target with `tests/fuzz/run.sh <build> <target> <work-dir>`
(seeds + dictionary regenerated, crash inputs in `<work>/<target>/crashes`); run by hand, a binary writes
`crash-*`/`timeout-*`/`oom-*` to the cwd. Never under `ulimit -v`: ASan reserves terabytes of address space, so
use `-rss_limit_mb`. `SPP_FUZZ` already turns on ASan + UBSan, so don't also pass `SPP_SANITIZER` unless you mean to change it.

Targets are functions in `tests/fuzz/targets.cpp` (module `spp.fuzz.targets`); a new one needs the function, its
`Targets()` entry and its name in `tests/fuzz/CMakeLists.txt`'s `foreach`. Commit each finding to
`tests/fuzz/regressions/<target>/` (kept byte-exact by `.gitattributes`, pre-commit and the spellcheckers) and
`SppFuzzRegressions` replays it in every gtest run, no fuzz build needed.

**Why:** a fresh clang tree without the gcc-toolchain C flag fails to link (wrong libstdc++), and the fuzz options
only work under clang.

**How to apply:** copy the coverage tree's cache flags when making a fuzz tree; plan items are P12.x in
`docs_wip/ci-production-readiness-plan.md` (untracked).

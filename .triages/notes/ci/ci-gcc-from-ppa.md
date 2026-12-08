---
name: ci-gcc-from-ppa
description: "Linux CI takes GCC 16.2 from ppa:ubuntu-toolchain-r/ppa (stable, not /test); the Clang lanes use its libstdc++ with no config; it keeps only its newest build"
updated: 2026-12-08
---

`.github/scripts/setup/install-gcc-linux.sh` adds `ppa:ubuntu-toolchain-r/ppa` and installs `gcc-N`/`g++-N` for the
major of `[pin.gcc]`, then fails unless `g++ -dumpfullversion` matches the pin. The Clang lanes run the same script
for its `libstdc++-N-dev`: clang picks the newest `/usr/lib/gcc/<triple>/N` itself, and `install-clang-linux.sh` only
checks that it selected that one. Runtime static linking is `SPP_STATIC_RUNTIME`'s (`cmake/Runtime.cmake`), for both.

From 2026-09-18 to 2026-12-08 GCC came from Homebrew instead, because the PPA consulted then was
`ppa:ubuntu-toolchain-r/test`, which only ever publishes trunk snapshots (its gcc-16 predates the PR125768 modules fix).
That needed Homebrew's binutils behind `COMPILER_PATH` (24.04's 2.42 rejected `.base64`), an awk strip of Homebrew's
specs file (it added brew's `--dynamic-linker` and an rpath to every link), and a `clang.cfg` plus
`SPP_CI_GCC_INSTALL_DIR`/`SPP_CI_CLANG_CXX_FLAGS` so clang found brew's headers and runtime. All of it is gone.

**Why:** the stable PPA and the `/test` PPA are easy to confuse, and only the stable one gets releases (16.2.0 for 26.04
on 2026-12-05). `check-self-contained.sh` still fails on a non-system loader or any RUNPATH, which caught the Homebrew
leaks; keep it.

**How to apply:** the PPA keeps only its newest build, so never pin a Debian version (`g++-16=16.2.0-8...`); a GCC bump is
`[pin.gcc]` alone once the PPA has it. If the PPA ever lags a needed release again, check its Launchpad API
(`getPublishedSources`, `source_name=gcc-N`) before reaching for another source.

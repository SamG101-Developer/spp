---
name: ci-gcc-from-ppa
description: "Linux CI takes GCC 16.2 from ppa:ubuntu-toolchain-r/ppa (stable, not /test); the Clang lanes use its libstdc++ with no config; it keeps only its newest build"
updated: 2026-12-28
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

**"has GCC 16.0.1, not the pinned 16.2" can mean the PPA was down, not that the pin is stale.** apt only warns when an
index cannot be fetched, so `add-apt-repository` exits 0, `retry` does not fire, and `apt-get install` takes Ubuntu's
own `g++-16` (`16-20260322`, which says 16.0.1). Launchpad's 503s did this to three Linux lanes on 2026-12-28 (run
52330698830). The script now runs `retry sudo apt-get update --error-on=any` after adding the PPA, so an outage is
retried and then fails as a download error; an outage of any other apt source on the runner fails it too. Look for
`Err:` lines on `ppa.launchpadcontent.net` in the log, and re-run the failed jobs, before touching `[pin.gcc]`.

**A PPA rebuild costs one full GCC build:** the build-tree cache key fingerprints `g++ --version`'s first line, which
from the PPA carries the package revision (`g++-16 (Ubuntu 16.2.0-8ubuntu1~26.04) 16.2.0`). A new `-9ubuntu1` of the
same 16.2 misses the tree, and as ccache cannot cache GCC's module compiles (upstream-watch U11), both GCC lanes then
compile everything (~10.5 min against 2-3 with a tree; run 48069898794, 2026-12-08, where `configure.sh` changes had
the same effect). Clang lanes hardly notice: ccache covers them.

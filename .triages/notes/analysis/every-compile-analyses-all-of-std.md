---
name: every-compile-analyses-all-of-std
description: "Every compile analyses the whole std, imported or not; SPP-STL #152 (matrix) made each gtest 1.45x slower and +63% memory; incremental compilation is the fix"
updated: 2026-12-08
---

spp analyses every std module on every compile, whatever the program imports, so std's size sets a floor under each
gtest. SPP-STL #152 (`dd241710`, serialization, matrix, bignum; +16% std lines) made a 4-line program's `spp build -m
rel --skip-vcs` go from 1.75 s / 987 MB to 2.53 s / 1,611 MB (same binary, 6 builds each, 2026-12-08), and CI's
per-test median rose ~1.5x on every platform (Linux ARM Clang 2.0 s → 3.1 s between runs 47703247202 and
47977332010, the only change in between being #152 and small compiler commits). `--emit-stats` counters roughly
doubled: `cls_instances_made` 6,717 → 12,719, `sup_instances_made` 31,007 → 59,736, `type_keys_distinct` 110k → 250k;
the extra time is in attaching-super-scopes (0.64 → 0.91 s, 811 → 1,361 MB) and analysing-semantics (0.39 → 0.58 s).
The maintainer attributes it to the matrix type's generics. On the 7 GB macOS runner three ~1.6 GB tests no longer fit,
which is the memory compression the CI load probe saw (see [[runner-concurrency-and-cell-times]]).

**Why:** a std addition nobody's test imports can still slow every test and every user build.

**How to apply:** measure a std change with the A/B in this note (a scratch copy of `tests/test_outputs/{spp.toml,ffi,
vcs}`, `src/main.spp` a trivial program, `vcs/std` checked out at each revision, `rm -rf out` and `spp build -m rel
--skip-vcs --emit-stats` per run). The planned fix is incremental compilation: analyse std once and reuse it. gtest
runs one process per test (gtest-parallel), so an in-process cache does nothing for the suite and an on-disk one would
skip only what comes before analysis (~12%, measured with the stages of 2026-11); the plan is a fork server that analyses std once and forks a child per test
(`docs_open/incremental-compilation.md`, "The test suite"). Analysing only the modules a program reaches is the other
lever.

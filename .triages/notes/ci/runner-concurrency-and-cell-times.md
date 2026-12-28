---
name: runner-concurrency-and-cell-times
description: "20 concurrent jobs (free) until ~2026-11-13, then 40 (Pro via the student pack); a PR run asks ~48 lane jobs + ~30 others; per-cell times"
updated: 2026-12-28
---

The account's runner limit is 20 concurrent jobs, all OSes together (macOS 5 of them), until about 2026-11-13, when
Pro (GitHub student pack) raises it to 40. A PR run asks for far more: 8 lanes of one build and 5 test cells each
(Rel/Dev × 2 shards, plus the STL/extras cell), then changes, version, lint, cppcheck, benchmarks, docs, security,
analysis and cross-codegen (~23 emit jobs, gated behind the Linux lanes).

Cell times, run 42721403742 (minutes): gtest shards Linux GCC 17-27, Linux Clang 21-32, Linux ARM GCC/Clang 16-17,
Windows MSVC 24-46, Windows ARM MSVC 28-31; STL/extras 13-18 on Linux, 1-2 on Windows; builds 2-16. About 580
runner-minutes of gtest per run, half of it Dev. Linux Clang's shards take twice the ARM lanes' for the same tests.

**Per-test time (2026-11-11, run 42876363131, GTest Rel 1/2, 1734 tests, 4 at a time):** median Linux ARM Clang 2.9 s,
Linux Clang 5.5 s, Linux GCC 5.0 s, Windows MSVC 8.2 s. One compile on its own is about as fast on each (the STL
conformance step: 25-35 s on Linux x64, 28 s on ARM, 30 s on Windows), so the gap is in running four at once.
gtest-parallel starts one worker per CPU (`--workers` from `gtest.sh`), 4 everywhere but macOS (3 CPUs, 2 workers since 2026-12-08). The x64 runners' 4 vCPUs are most likely 2 cores with SMT, while
ARM's are 4 real cores, which matches x64 Linux at ~2x. Windows' extra ~1.5x is not per-process cost: measured
2026-11-13 from gtest-parallel's per-test times, a test that does nearly nothing takes 16 ms on Windows against 6 ms on
Linux, ~10 ms a process, ~20 s a 1,747-test shard. The time is in each test's compile (median 5.2 s Windows, 3.4 s
Linux; most compile a program with the std). Not Defender: `exclude-defender-windows.sh` reports real-time protection
already off on the image. Windows MSVC on PRs tried 2 workers (2026-11-11, a `gtest-workers` lane input): a wash
(2026-11-13 run: 5.2 s median a test against 8.2 s with 4, 1.6x, so ~60 min a shard either way; the runner is
compute-bound), so the input was removed again (2026-11-13) and every lane runs one worker per CPU. Half the workers
only pays if each test gets more than 2x faster (the shard then finishes sooner); between 1x and 2x it shows contention
but the shard is slower. Compare the median per test as well as the cell time.

**macOS (2026-12-08, run 48031866536, GTest Rel 1/3):** 3 vCPUs (`Apple M1 (Virtual)`), so 3 workers; median 4.5 s a test
against Linux ARM Clang's 3.2 s at 4 workers (same tests: mac/ARM ratio median 1.48, p10 1.23, p90 1.81), a do-nothing
test 20 ms against 8 ms. Throughput is ~2x below ARM a shard. macOS builds without mimalloc (`SPP_NO_MIMALLOC_GENEX`'s
Darwin term, aaa77d6a 2026-09-11 "for now", after spp_tests crashed listing its tests); untested whether that still
crashes or how much it costs. The STL + Codegen cell runs its steps in parallel, so its step times are no single-compile
measure.

**xcode-27 (2026-12-08, run 48052994098, GTest Rel 1/2):** same 3-vCPU virtual M1, but a median 8.6 s a test, 2.0x
macos-26's on the same tests (p10 1.39, p90 2.69), while Linux ARM moved 1.08x between the same commits; so the image,
not the code. Every macOS shard hit the 90-minute cell timeout at about 1,964 of 2,088 tests. Test cells (gtest and the
extras cell) now time out at 120 minutes (one `timeout-minutes` in `_test.yaml` since 2026-12-08, no longer per
suite), as the build job already did; 2,088 tests at 8.6 s over 3 workers is ~100 minutes, so a 2-shard macOS cell
barely fits. The cost is not per process (tests under 200 ms gain ~16 ms) but
proportional to the work (2.0-2.2x for anything over 200 ms), with the same brew LLVM 23.1.6 (its `arm64_golden_gate`
bottle against `arm64_tahoe`). No runner-images issue or community discussion reported it (searched 2026-12-08); the
nearest are #15460 (brew bottles there want macOS 27.2, the image was 27.0.1) and #15313 (xcode-27 xlarge under memory
pressure never swaps). Image 20261207 (macOS 27.2.1, #15491) was rolling out the same day. Since then `gtest.sh` runs `.github/scripts/test/macos-load-probe.sh`
on macOS: a snapshot before the tests (RAM, OS build, load, memory free %, swap, compressor and pageout counters, top
processes), then a sample every 5 minutes and one at the end, all as `probe:` lines in the shard's log (`grep probe:`).
Removed 2026-12-09 (in git history if the slowdown needs measuring again). (Partly explained 2026-12-08: SPP-STL #152 made every test ~1.5x slower and +63% memory on
every platform the same day, see [[every-compile-analyses-all-of-std]]; the xcode-27-vs-macos-26 comparison used a
pre-#152 macos-26 baseline.) **CI went back to macos-26 on 2026-12-08** (2 workers reverted to 3 with it; the probe and the Spotlight step stay).

**First probe output (2026-12-08, run 48131053018, xcode-27):** the memory compressor is thrashing. Over 35 minutes
cumulative compressions went 67 GB → 458 GB and decompressions 32 → 213 GB (~190 MB/s compressed), with the compressor
holding 2.7-3.3 GB of pages in 0.9-1.1 GB and 0.2-1.5 GB free; never any swap-outs (as in runner-images #15313).
`memory_pressure`'s "free percentage" (72-76%) counts compressible memory and is no guide here. The three `spp_tests`
workers (0.2-1.2 GB RSS each) get 75-93% CPU each; the load average is 37-70 on 3 CPUs, threads stalled on
decompression faults, since spp itself starts no thread pool. The GitHub agent `provjobd` takes 10-18% of a core.
No macos-26 probe to compare yet, so whether 27 compresses more aggressively or has less free RAM is open. So `gtest.sh` runs macOS at 2 workers (of 3) from 2026-12-08, on trial: it
pays only if a test gets more than 1.5x faster (median 8.6 s at 3 workers), and the probe's compression rate should
drop. Compare both on the next run; go back to `cpus` if not. The Windows 2-worker trial (2026-11-11) was a wash, but
Windows was compute-bound, not short of memory. At 2 workers (run 48150627009, 20:35-20:45) compressions fell to 32-52 MB/s (from ~190),
decompressions to 6-13 MB/s, load to 6-8, with each `spp_tests` at 1.0-1.5 GB and 76-99% CPU; free memory still ~70 MB.
The freed core then showed Spotlight indexing (`mdsync` up to 25%, `mds`, `mds_stores`), presumably of the files the
tests write, and `provjobd` at 13-22%. Shard throughput at 2 workers not yet measured (baseline at 3: 176 tests in the
first 10 minutes, median 10.4 s, run 48131053018). Since then `_test.yaml` runs `disable-spotlight-macos.sh` (`sudo mdutil -a -i off`) before
every macOS cell, gtest and extras; the probe's top-6 list should no longer show `mds`/`mdsync`.

**Shard counts (2026-11-13; Windows 3 since 2026-12-08):** the Windows lanes (MSVC, clang-cl, ARM MSVC; the release
Windows lane) run 3 gtest shards, Linux and macOS 2. Windows went from 4 to 3 when clang-cl's build first passed
(sccache off) and its 8 shards, with Windows ARM's 8, held 16 of the 40 slots while the required Linux GCC lane's tests
queued (run 48069898794); 3 frees 6 slots a PR. macOS stays at 2 because of its 5-slot cap: Rel/Dev at 2 shards plus the extras cell is
exactly 5 cells. At 4 shards the 9 cells take two rounds of half-length shards, which ends no sooner. The cap is
still 5 on Pro: macOS went to 3 shards (152bbbec), 7 cells, and run 48031866536 (2026-12-08) held exactly 5 macOS jobs
with 18 of 40 slots in use; the 7th cell (Rel 3/3 there) waits for a whole shard to finish. Back to 2 the same day (pr.yaml and post_merge.yaml's
release lane). The macOS cap is GitHub's per-plan hosted-runner limit (5 on Free, Pro and Team); other OSes have no own
cap and share the 40.

**Why:** sharding and modes are chosen against this budget; with 20 slots the cells queue behind each other.

**PR modes (2026-12-08):** Dev (O0 with debug info, the only mode that runs spp's debug-info emission) runs on one
PR lane per debug-info format, Linux ARM Clang (DWARF) and Windows MSVC (CodeView); the other six lanes are
`modes: rel`, and macOS takes 3 Rel shards (3 jobs, under its 5-job cap). 21 gtest jobs a PR instead of 32.
Post-merge mirrors it: Linux GCC Rel x3, the release lanes Linux ARM Rel x2, macOS Rel x4, Windows Rel+Dev x4
(CodeView); only the coverage lane keeps Rel+Dev on Linux, since the debug-info code runs only in Dev and would
otherwise show as uncovered. Linux GCC and coverage (`_coverage.yaml`'s build call) run 3 shards since 2026-12-08: at 1 shard each mode was ~4,180 tests, ~90 minutes for GCC and past the 120-minute cell timeout with
coverage instrumentation. The differential suite (21 programs, Linux) is no substitute for Dev: it
compares program output, not the compile of every gtest fixture at O0.

**How to apply:** if runs queue badly, the cheap cuts are Dev mode on Linux GCC and Windows MSVC only, and Rel-only
single-shard lanes for clang-cl and Windows ARM (required since 2026-12-08, so a cut there is a coverage call): `modes:`/`shard-count:` inputs in `pr.yaml`, ~35-40% fewer
runner-minutes. See [[job-graph-layout]].

**Starvation at 40 (2026-12-08, run 48147629384):** with the Windows lanes at 3 shards, the test cells alone asked
46 slots (Linux 4 × 5, Windows 3 × 7, macOS 5) plus Clang-Tidy and CodeQL, so 40 ran and macOS's 5 cells, queued last
(its build finishes last), waited for a slot; Actions has no job priority. All PR lanes went back to `shard-count: 2`
(40 test cells); the Windows x64 release lane in `post_merge.yaml` keeps 3, as a release run has few lanes.
**How to apply:** count a PR run's test cells (lanes × (2 × shards + 1)) against 40 before adding a shard.

**Extras alongside gtest (2026-12-27):** a PR run has 32 gtest cells (Linux GCC 3, Linux Clang 3, ARM GCC 2, ARM Clang
4, macOS 4, MSVC 8, clang-cl 4, ARM MSVC 4) and 8 extras cells. With the extras after the shards, three full runs
peaked at 34 jobs, and the lanes ended at 75-99 minutes, held up by the codegen checks (21-49 minutes on Linux, 21-35
macOS, 10-17 Windows; every other extras suite is 5 or less). The extras now need only the build (since 2026-12-28 as a cell of the same matrix), and Fuzz waits for the
Linux lanes. Simulated from those runs' timings, not yet measured: a peak of 41 (the 40 cells and CodeQL), and lanes
ending at 51-64 minutes. macOS sits at exactly its 5-job cap.
**How to apply:** there is no headroom left: a new shard or lane queues, and a fifth macOS shard goes over the cap.

---
name: spp-run-binary-memory-cap
description: "Why running the compiled S++ binary used to kill WSL, and the ulimit guard that stops it"
updated: 2026-12-21
---

Repeated "WSL crashed" events during 2026-08-31 were **not** the harness: the kernel OOM-killer was
killing the compiled S++ test binary (`project/out/project`, `anon-rss:15549312kB`) and taking the VM
with it. Confirmed via `dmesg | grep -i oom-kill`.

Root cause was an unbounded allocation loop, not a leak — see [[spp-full-width-shift-is-poison]].

`GlobalAlloc::allocate` already maps a null `malloc` to `AllocOomErr`, but **on Linux that branch is
unreachable by default**: overcommit hands out address space, `malloc` succeeds, and the process dies
when it touches the pages. The allocator cannot defend the machine on its own.

Fix: `WithMemoryLimit()` in `sources/spp/cli.cpp` prefixes `ulimit -v <kb> && ` onto the `std::system`
command in both `HandleRun` and `HandleTest`. Default 90% of physical memory (`sys::GetPhysicalMemoryBytes`;
16 GiB if `sysconf` fails), overridable with `SPP_MEMORY_LIMIT_KB` (0 disables). This makes `malloc` genuinely return null at the cap, so `AllocOomErr` fires as designed
and a runaway reports itself instead of killing the box. Verified not to affect a normal run.

**Why a RAM fraction, not a fixed size (2026-11-28):** the old fixed 16 GiB default equalled the WSL VM's
`memory=16GB`, and `ulimit -v` counts address space, so a program could fill the VM before reaching it; the
August OOM kill was at ~15.5 GB resident, under the cap. The cap is not tied to std stability: it guards any
runaway allocation in user `.spp` code.

**No cap on macOS or Windows (2026-11-02):** `WithMemoryLimit` returns the command unchanged on both. macOS's
`ulimit -v` fails with `cannot modify limit: Invalid argument`, and the `&&` then skipped the binary, so `spp test`
reported 0/554 in the STL conformance step. Keep the `&&` elsewhere: `;` would run uncapped whenever `ulimit` fails.

**Harness trap (2026-09-13):** never launch `spp test`/`spp run` from a shell that already ran `ulimit -v` (as the
gtest runs do). bash's `ulimit -v` sets the hard limit too, so the per-test `ulimit -v <kb>` cannot raise it: every
test prints `ulimit: error setting limit (Operation not permitted)`, "A test did not finish", and the suite reports
0/516 - which looks like a compiler regression and is not. Start `spp test` before the `ulimit`, or from a fresh shell,
or set `SPP_MEMORY_LIMIT_KB=0` for that one run. The same holds for `tests/codegen/run.sh`: under a
`ulimit -v`, `check-run-args`, `check-run-lib` and `check-transitive-deps` fail (`spp run` exits 2) and every other check
passes (seen 2026-12-21); run the suite without one.

**Do not remove this to "speed something up".** Without it, any non-terminating allocation loop in
`.spp` code is a machine-killer, and those are easy to write — see `no-benchmark-runs` for the
related rule about not looping the binary.

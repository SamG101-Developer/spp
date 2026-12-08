---
name: cross-run-blockers-sparc64
description: "Why sparc64 is the one Linux cross-codegen entry that is emit-only (its ABI's PLT is writable and executable), and why m68k's unit tests cannot link (LLVM's 16-bit PIC reach)"
updated: 2026-12-08
---

As of 2026-10-26, 15 Linux cross targets link and run under qemu in `_cross_codegen.yaml`, and musl links and runs in
Alpine (`run-in: "alpine"`, `install-alpine-musl-linux.sh`); sparc64 alone is emit-only. aarch64_be has no Ubuntu
gcc: `toolchain: "arm-gnu"` fetches Arm's release (`[pin.arm-gnu]`), whose sysroot qemu reads via `SPP_CI_QEMU_SYSROOT`.

- **sparc64**: GNU ld's SPARC64 PLT is writable+executable by ABI (the dynamic linker patches it; no secure-PLT). Both sppc's `libsppc.so` and spp's own PIE get an RWE segment, which spp's W^X link checks reject. Needs a policy decision (exemption or stay emit-only), not a CI fix.
- Fixed, for reference: **m68k** (LLVM writes absolute `R_68K_32` relocs into `.eh_frame`, failing `-z text`) runs because spp emits no unwind tables there and the entry turns `ffi_unwind_guard` off. **32-bit powerpc** hit the same RWE-PLT check through LLVM's default BSS PLT; spp now sets `+secure-plt` on ppc32 Linux, as Debian's gcc (`--enable-secureplt`) does.
- **m68k unit tests** (2026-11-02): LLVM's m68k PIC code reaches calls and the GOT through 16-bit displacements, so `.text` past about 32 KB fails with "relocation truncated to fit: R_68K_PC16 / R_68K_GOT16". `-code-model=large` alone still emits `PLT16` and `GOT16`, and `-mcpu=M68020` doesn't help. So m68k is non-PIC with the large code model and links `-no-pie` (`TargetIsPositionIndependent`), which gives up PIE there.
  - **Safe stack has the same limit:** its `__safestack_unsafe_stack_ptr` read is `R_68K_GOT16` + `R_68K_TLS_IE16` even when non-PIC, and the pass runs after `lto.ll` is written, so running `llc` on that IR doesn't show it. An m68k program over about 32 KB also needs `memory.stack.split` off, and CI's matrix doesn't set that yet, so the unit test step still fails at the link.
  - **Tests hang:** with `split` off, 451/554 pass run alone under qemu: 72 segfault, 10 abort, and 21 hang idle in a test (`test_fill_overwrites_every_slot`, `step_by`, integer `String` rendering). `spp test` has no per-test timeout, so a whole-suite run waits forever, up to the job's 90 minutes.
  - **Cause (2026-12-01): LLVM m68k backend puts a register copy between a flag-setting op and its branch.** On m68k `move` to a data register sets N/Z, so `or.l %d2,%d0; move.l %d4,%d0; beq` tests the copy, not the `or`. In `try_capacity_grow_amortised` a successful realloc then returns `Err` (i64 0); since ~2026-11 even the emit step's hello-world dies (an append aborts, abort's eprintln appends again, recursion to the 8 MB guard: SIGSEGV at `0xc0000ffc`). Stock `llc-23` (23.1.7) reproduces it at -O1/-O2 from CI's `cross-ir-m68k` artefact; -O0 spills with `movem` (flags untouched) but has other failures. `[upstream-watch]` entry pending.

**Why:** these look like CI breakage but are target ABI/backend limits.
**How to apply:** don't move sparc64 into the run-capable `emit` matrix (with `qemu:`) until the above is decided; since
2026-12-08 it and the other object-only targets are rows of the `emit-only` job's `TARGETS` table
(`triple;arch;layout;off`) in `_cross_codegen.yaml`, run in turn in one job. A new 32-bit target failing with "segment both writable and executable": check for a secure-PLT-style target feature before blaming the linker. Local harness gotcha: PyYAML (YAML 1.1) parses a matrix key `off` as boolean False; GitHub (YAML 1.2) doesn't. See `ci-pipeline-refactor-plan`.

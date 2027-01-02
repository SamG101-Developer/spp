---
name: hexagon-toolchain
description: "The hexagon-unknown-linux-musl cross-codegen row: Qualcomm's clang behind a gcc-named wrapper that adds libunwind, our qemu, and the sppc SPP-STL ships"
updated: 2026-12-31
---

`hexagon-unknown-linux-musl` links and runs in `_cross_codegen.yaml` (`toolchain: "hexagon"`), with `sls scrub cfi bti`
off. No Debian or Ubuntu gcc targets it, so `install-cross-gcc-linux.sh` fetches Qualcomm's release (`[pin.hexagon]`:
clang, lld, musl, compiler-rt, libunwind).

- **The wrapper adds `-l:libunwind.a`:** `hexagon-linux-musl-gcc`, the name spp links with, runs Qualcomm's clang. gcc
  links its unwinder by itself; this clang does not, and any program with cleanups then fails on `_Unwind_*`.
- **qemu:** only our fork, `spp-2026.12.31` or newer. It has `qemu-hexagon` and an `mremap` fix, without which each
  program takes many seconds to start.
- **sppc:** SPP-STL ships `ffi/sppc/hexagon-linux-musl/` since 2026-12-31, and the row passes on GitHub.
- **sppc's `_build.yaml` pins the same toolchain by hand:** move it when `refresh-pins.sh` moves `[pin.hexagon]`.

With an unshipped sppc put into std (2026-12-31, locally): the hello-world runs, `check-ffi-abi.sh` gives 650 of 650 and
all 983 std tests pass.

- **"failed to compute relocation: R_HEX_32_PCREL" is harmless, and not printed since 2026-12-31**
  (`PrintDwarfWarning`, [[source-line-table]]): `BuildLineTable` opens the object with
  `llvm::DWARFContext`, which applies every relocation it finds, `.eh_frame`'s too, and LLVM's `RelocationResolver.cpp`
  knows only `R_HEX_32` (still so on main, 2026-12-31). One warning per `.eh_frame` relocation; the `.debug_*` sections
  use `R_HEX_32` alone, and a Hexagon backtrace gives the same source lines as a native one.

**Why:** a failure in this row is more likely the toolchain, qemu or a missing sppc than the backend.
**How to apply:** check those three first. Related: [[ffi-struct-params-c-abi]], [[cross-run-blockers-sparc64]].

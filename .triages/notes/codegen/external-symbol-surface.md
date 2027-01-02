---
name: external-symbol-surface
description: "What a linked spp program needs from outside its own object, by source: libm, compiler builtins, libatomic, libgcc_s, crt files, libc via sppc"
updated: 2026-12-22
---

Measured 2026-12-21 with `nm -u` on std's rel test object (x86_64), and on std's dev `lto.ll` run through `llc-23`
for a few other triples. `sppc_*` imports are left out of these lists.

- **libm** (`-lm`, `CcLinkCommand`): `sin cos pow exp log asin atan2 sinh cosh fma trunc truncf powf sinf`... std's
  `float_*_ieee` intrinsics emit `llvm.sin` etc., and LLVM lowers those to libm calls. `trunc`/`floor` are calls too on
  baseline x86-64, which has no SSE4.1.
- **Compiler builtins** (libgcc.a, which `cc` adds without being asked): F16 on every target (`__extendhfsf2`,
  `__truncdfhf2`). On 32-bit targets (i386, mips, ppc): `__udivdi3 __umoddi3`. On sparcv9: `__multi3 __clzdi2`.
  On armv7hf: `__aeabi_uidiv __aeabi_uldivmod __gnu_h2f_ieee __aeabi_unwind_cpp_pr0`. Soft-float and F128 targets
  need more.
- **libc, called by the object itself:** `exit atexit` (`llvm_entry.cpp`), `__stack_chk_fail`, and at O3 also
  `memcpy memmove memset`, which LLVM inserts.
- **libgcc_s:** `__gcc_personality_v0`, used only by the FFI unwind guard (`llvm_harden_codegen.cpp`). MSVC targets
  use `__C_specific_handler` there instead (`_except_handler3` on 32-bit x86 MSVC).
- **libatomic** (`-latomic`): only when `ImportsAtomicLibcalls` finds `__atomic_*` imports. armv5 instead gets
  `__sync_*` from libgcc ([[arm-narrow-atomics-sync-libcall-extension]]).
- **Added by `cc`:** `Scrt1.o`/`crt1.o`, `crti.o`, `crtn.o`, and gcc's `crtbegin(S).o`/`crtend(S).o`, plus the
  `ld-linux` interpreter.
- **MSVC:** `libcmt libvcruntime libucrt kernel32`, plus `_fltused`, `__security_cookie` and `__chkstk`.
- **sppc** imports 168 glibc symbols: syscall wrappers, about 45 `pthread_*`, the malloc family, stdio, str*,
  `dl_iterate_phdr`, `dladdr`, `backtrace`, `getauxval`, `getrandom`, signals, and `__tls_get_addr`.
  `__safestack_unsafe_stack_ptr` is defined by sppc. `__spp_lines` is defined by spp's own line-table object.

**Why:** this is the list to start from when replacing an external library in-house (libm, builtins and libatomic in
S++, then libc). Nothing else wrote it down.

**How to apply:** count it again before relying on it (`nm -u` the object; `readelf -d` the executable for NEEDED).
To get another target's builtins without a cross build, take a `lto.ll`, delete its `target` lines, `target-cpu` and
`target-features`, and the kcfi bundles, then run `llc-23 -mtriple=...`. Soft-float triples abort in llc
("Do not know how to soften") once their features are stripped.

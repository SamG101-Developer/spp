---
name: sccache-expands-response-files
description: "sccache expands a C/C++ @response file and respawns the compiler with the full list; spp.asts._all's 321 -fmodule-file args pass Windows' 32767-char limit (os error 206)"
updated: 2026-12-08
---

The Windows clang-cl lane fails compiling `headers/spp/asts/_all.ixx`: `sccache: error: failed to spawn Command {
clang-cl.exe -E ... }` / `caused by: The filename or extension is too long. (os error 206)`, ninja code 4294967294. ninja
hands clang-cl the module map as an `@...modmap` response file; sccache expands it to run the preprocessor, and the
expanded command (321 `-fmodule-file=` arguments, 35,865 characters in run 48049505474) is over Windows' 32,767-character
`CreateProcess` limit. Every clang-cl run since 2026-12-04 (`806bf361`) stops here; it was hidden before by the
[[clang-cl-std-apply-mangling-crash]], which stopped the build earlier.

Upstream (checked 2026-12-08): mozilla/sccache #2397 (open since 2025-05, no maintainer reply, no linked PR) is the
generic report; #3053 is its Rust duplicate. The only fixes are Rust's: #3026 (merged 2026-11-14, in 0.20+) spawns rustc
through a response file when the line is too long, after #2789 (closed). No PR or branch covers C/C++, and `msvc.rs` has
expanded `@` files into the preprocessor command (`preprocess_cmd`) since well before 0.16, so the Rust projects' pin to
0.16 would not help here. `[pin.sccache]` is 0.21.0. Every report and every project linking #2397 (16 on
2026-12-08) is Rust under cargo, and those should be fixed by #3026 (firezone unpinned after it); the original #2397 report
names no compiler. A C/C++ patch would fix only this case, so it belongs under #2397 as the first C/C++ report.

**Why:** it grows with every AST module `_all` re-exports, so shortening paths only buys time.

**How to apply:** a lane whose build reaches `_all.ixx` under sccache on Windows needs sccache off for that lane (or
the C/C++ side of #3026 upstream). Since 2026-12-08 setup-toolchain turns the cache on for `clang`
only (GCC and cl.exe module compiles are uncacheable anyway, U11/U12), so clang-cl and MSVC run without sccache and
`configure.sh` clears the launcher (a restored build tree would otherwise keep `sccache`). Widen that condition once an
sccache release has the C/C++ fix. The MSVC lanes build `_all.ixx` under the same sccache (run 48049505474); why they
escape it was not checked.

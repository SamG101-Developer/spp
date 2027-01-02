---
name: cmake-stale-module-objects
description: "cmake/ninja silently skips rebuilding a changed C++ module TU; touch the .cpp when a change seems to have no effect"
updated: 2026-12-24
---

The ninja build sometimes does not rebuild a changed `.cpp` in this project's C++20 module setup, and the build
reports success while the binary still holds the old object. It has bitten twice, both times costing a full
build-and-run cycle to diagnose:

- Adding a virtual override (`FunctionImplementationAst::DiscardsFinalMember`) linked with
  `undefined symbol: ... DiscardsFinalMember() const` even though the definition was right there in the file.
- Registering a builtin in `sources/spp/analyse/utils/builtins.cpp` had no effect - the compiler still raised
  `compiler_builtin function 'std.mem.ops.drop' is not registered in kBuiltinFuncs`.

**How to apply:** when an edit appears to have had no effect - an undefined symbol for something you just defined, or
a registration/table entry the running binary does not see - do not go looking for a logic error first. `touch` the
`.cpp` (and any TU that consumes its interface) and rebuild. Both times that was the whole fix.

**A crash can be the symptom too** (2026-12-07): `parser_base.ixx` gained members (whitespace tables) filled in
`parser_base.cpp`'s constructor, both saved after their objects were built, and ninja rebuilt neither. The binary ran
the old constructor against code reading the new members, and every compile segfaulted in
`ParserSpp::ParseTokenRaw` (a load through an empty vector's null data pointer). Compare the `.o` times under
`CMakeFiles/spp_lib.dir/` with the sources before debugging the code; touching the `.ixx` and `.cpp` fixed it.

**An interrupted build leaves 0-byte objects** (2026-10-16: the session ended mid-build). Ninja then treats them as up
to date, and the link fails with `undefined symbol` for whole classes (every `GenericParameterAst` member) in files
nobody edited. Fix: `find <release build dir> -name '*.o' -size 0 -delete` (check `*.gcm` too), rebuild.

**ninja 1.13.2 can crash regenerating the module graph** (2026-12-24, after a build was stopped part-way):
`Plan::RefreshDyndepDependents: Assertion "edge && !edge->outputs_ready()" failed`, on every rerun. Fix, in the build
folder: `ninja CMakeFiles/spp_lib.dir/CXX.dd`, then build. If that build then fails with `failed to read compiled
module: No such file or directory`, build the missing modules' `.ixx.o` by name first (`ninja
CMakeFiles/spp_lib.dir/headers/spp/utils/interner.ixx.o`), then build again.

**A deleted module file is still built** (2026-11-20, removing `array_literal_ast.ixx`). The `CONFIGURE_DEPENDS` glob
did not drop it, and the build failed with `cc1plus: fatal error: .../array_literal_ast.ixx: No such file or
directory`. Fix: rerun the configure step (`cmake <build dir>`), then build.

## `git stash` can silently de-sync a module interface from its implementation (2026-09-04)

Using `git stash push -- <files>` / `pop` to get a pristine baseline restored a **stale**
`sources/spp/asts/type_identifier_ast.cpp` while `headers/.../type_identifier_ast.ixx` kept the newer version. The
header declared a method the .cpp no longer defined; because the only call site was also in the reverted .cpp, it
**built and linked with zero errors** and five compiler behaviours silently stopped working.

`-Werror` will not catch this shape. After any stash/apply/checkout cycle, grep for a marker from every edit you made
before trusting the tree, and re-run the behavioural check - do not rely on "it built".

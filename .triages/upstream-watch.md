# Upstream watch

Features and fixes in third-party projects that this compiler is waiting on, with what we do meanwhile and what to
change once they land. Scan it on each dependency bump (LLVM, GCC, clang, MSVC, CMake, CI actions), or every few months:
run each entry's check, update its status and "last checked" date, and move what has landed to "Resolved".

Each entry gives:

- **Library:** the project, and where the work happens.
- **Want:** what we are waiting for.
- **Why:** what it would let us do.
- **Meanwhile:** our workaround, and where it lives.
- **Status:** what is known, with dates.
- **Check:** how to tell whether it has landed.
- **When it lands:** what to change here.
- **Last checked:** when the status was last confirmed (from a note, or checked directly).

| #   | Library          | Want                                                            | Last checked |
| --- | ---------------- | --------------------------------------------------------------- | ------------ |
| U1  | LLVM             | New pass manager codegen pipeline on every target               | 2026-12-26   |
| U2  | GCC              | `extern "C++"` forward declarations across modules              | 2026-12-26   |
| U3  | GCC              | `lookup_mark` ICE on unqualified calls and cross-module friends | 2026-12-26   |
| U4  | GCC              | "Bad file data" reading a compiled module cluster               | 2026-12-26   |
| U5  | clang            | Implicit destructor ICE in an importer (`GetVTTParameter`)      | 2026-12-26   |
| U6  | MSVC STL         | `std::string + std::string_view` (P2591)                        | 2026-12-26   |
| U7  | MSVC             | Inline bodies from a GMF instantiated in importers              | 2026-12-26   |
| U8  | CMake            | `vs_link_exe` treating a leading `@` as a response file         | 2026-12-26   |
| U11 | ccache, sccache  | Caching C++20 module compiles from GCC                          | 2026-12-26   |
| U12 | sccache          | Caching C++20 module compiles from cl.exe                       | 2026-12-26   |
| U13 | LLVM             | PC-relative EH pointers on m68k under PIC                       | 2026-12-26   |
| U15 | LLVM             | SafeStack checking a canary through the target's own route      | 2026-12-26   |
| U16 | LLVM             | AArch64 SLS indirect-call thunks named for Mach-O               | 2026-12-26   |
| U17 | qemu             | `getsockopt` of `SO_RCVTIMEO`/`SO_SNDTIMEO` under linux-user    | 2026-12-26   |
| U18 | qemu             | ppc32 rt sigreturn CFA missing `RT_SIGFRAME_ADJUST` (vDSO)      | 2026-12-26   |
| U19 | qemu             | loongarch64 sigreturn CFA register and return column (vDSO)     | 2026-12-26   |
| U20 | LLVM             | ARMv5 sub-word `__sync_*` results sign- vs zero-extended        | 2026-12-26   |
| U21 | LLVM             | m68k 16-bit PC-relative and PLT relocations in large programs   | 2026-12-27   |
| U22 | MSVC             | Implementation units see the interface's using-declarations     | 2026-12-26   |
| U23 | MSVC             | Templates keep using-declared names when instantiated elsewhere | 2026-12-26   |
| U24 | LLVM             | `Module::renumberMetadataForAssembly()` (LLVM 24)               | 2026-12-26   |
| U25 | LLVM             | `HasRunOnLoopT` out of an anonymous namespace (#233326)         | 2026-12-26   |
| U26 | LLVM             | KCFI type id kept in the function's atom on Mach-O (#241037)    | 2026-12-26   |
| U27 | LLVM             | SafeStack pointer accessor on Windows (DLLs cannot export TLS)  | 2026-12-26   |
| U28 | GCC, clang, MSVC | P2243R0: C language linkage for templates (C++29, as a DR)      | 2026-12-26   |
| U29 | LLVM             | SafeStack keeps a moved variable's debug location a frame slot  | 2026-12-26   |
| U32 | MSVC STL         | `std::optional<T&>` (P2988)                                     | 2026-12-26   |
| U33 | LLVM             | ConstraintElimination facts from post-increment latch exits     | 2026-12-26   |
| U34 | LLVM             | `llvm.convert.*.arbitrary.fp` on RISC-V, LoongArch, soft float  | 2026-12-26   |
| U35 | LLVM             | `llvm/ABI` C calling convention rules for more targets          | 2026-12-26   |

## U1. LLVM: the new pass manager's codegen pipeline on every target

- **Library:** LLVM (`llvm/lib/Target/*`, `llvm/include/llvm/Passes/CodeGenPassBuilder.h`).

- **Want:** `TargetMachine::buildCodeGenPipeline` (the new pass manager's codegen pipeline) implemented by every backend
  the compiler builds for, and the default for object emission.

- **Why:** object emission is the last use of the legacy pass manager here. With it, one pass manager drives both
  optimisation and codegen.

- **Meanwhile:** `codegen::EmitObjectFile` (`../sources/spp/codegen/llvm_target.cpp`) emits through
  `llvm::legacy::PassManager` and `addPassesToEmitFile`. See next-steps N5.6.

- **Status (2026-10-24):** the LLVM docs still say target-dependent codegen uses the legacy pass manager, and there is
  no published timeline or removal date. The base `buildCodeGenPipeline` answers "not overridden". On trunk it is
  implemented by:

  - X86 (`X86CodeGenPassBuilder.cpp`, since 2024-01, 56 commits, active);
  - WebAssembly (since 2026-07, active);
  - RISC-V (since 2026-08, a "skeleton");
  - NVPTX (since 2026-08);
  - MIPS and SPARC (new by 2026-11-07);
  - SystemZ (`bff8793c57a6`, 2026-11-09);
  - AVR (2026-10-28), XCore (2026-10-29), VE (2026-11-02) and SPIRV (2026-08);
  - AMDGPU, BPF, Lanai and MSP430.

  DirectX is in review (#244834, 2026-11-21). None on trunk (2026-11-25): AArch64, ARM, PowerPC, LoongArch, M68k,
  Hexagon. Even on X86 it is experimental
  (`llc -enable-new-pm`). In the installed LLVM 23, only X86, AMDGPU, BPF, Lanai and MSP430 have it.

  LLVM 23 still registers 26 shared codegen passes as `DUMMY` (unported, so skipped), among them `machine-combiner`,
  `funclet-layout`, `cfguard-longjmp`, `machine-outliner` and GlobalISel; trunk is down to 10 (`38d26ea2de5c`,
  2026-11-24), with `machine-combiner`, `funclet-layout`, `cfguard-longjmp` and GlobalISel gone from it but
  `machine-outliner` still `DUMMY`. Nothing ships on it: clang 23 drives codegen through the legacy pass manager.

  LLVM 24 adds `llvm::runCodeGenPipeline` (`llvm/Passes/RunCodeGen.h`, `dca328efcdee`, 2026-09-03), which clang,
  flang and LTO now call. It takes the new pass manager where `TargetMachine::shouldDefaultToNewPM()` says so (only
  MSP430 and Lanai on 2026-11-25) and the legacy one otherwise, so the per-target split is kept upstream. Its legacy
  path also adds the TTI, `TargetLibraryInfo` and `RuntimeLibraryInfoWrapper` passes. `EmitObjectFile` adds them too
  since 2026-11-10 (byte-identical objects on 8 targets, std test binary included). Its `RuntimeLibraryInfoWrapper`
  call reads `TargetOptions::FloatABIType`/`ExceptionModel`/`EABIVersion`, which LLVM 24 removes: the bump has to
  replace it.

- **Check:** for each target in the cross-codegen list, does
  `llvm/lib/Target/<T>/<T>CodeGenPassBuilder.cpp` exist, or does `<T>TargetMachine.cpp` override
  `buildCodeGenPipeline`? Does `llvm/docs/NewPassManager.md` (Markdown since the LLVM 24 docs move) still say codegen
  uses the legacy pass manager (it did on 2026-11-10)? Locally:
  `nm -C libLLVM<T>CodeGen.a | grep "TargetMachine::buildCodeGenPipeline"`.

- **When it lands:** on the LLVM 24 bump, replace the body of `EmitObjectFile` with one `llvm::runCodeGenPipeline`
  call: each target moves to the new pass manager as LLVM flips its `shouldDefaultToNewPM`. Do not keep our own
  split by target. Once every target the compiler builds for is flipped, nothing is left to do.

- **Last checked:** 2026-12-26 (trunk target directories, `shouldDefaultToNewPM` overrides, `MachinePassRegistry.def`
  and `NewPassManager.md`, which still says codegen uses the legacy pass manager. New since 2026-11-25: LoongArch
  (2026-11-30), DirectX (2026-12-02), PowerPC (2026-12-08) and M68k (2026-12-23) have a pipeline, so AArch64, ARM and
  Hexagon are the ones left; SPIRV joins MSP430 and Lanai in defaulting to it; 4 passes are still `DUMMY`).

- **Sources:** [NewPassManager docs](https://llvm.org/docs/NewPassManager.html),
  [pipeline construction RFC (2025)](https://discourse.llvm.org/t/rfc-codegen-new-pass-manager-pipeline-construction-design/84659),
  [CodeGenPassBuilder introduction (D83608)](https://reviews.llvm.org/D83608).

## U2. GCC: `extern "C++"` forward declarations across modules

- **Library:** GCC (C++ modules, `gcc/cp/module.cc`).
- **Want:** three bugs fixed, none of which clang has.
  1. A forward declaration merges only from a direct import: an intermediate module that does not redeclare the type
     gives "marked 'override', but does not override".
  1. An importer cannot redeclare a non-exported purview declaration whose definition is reachable but not visible (
     "conflicting declaration", then "not declared"). A GCC 16 regression: 14.2 to 15.2 accept it.
  1. GMF and purview declarations of one type mixed along an import chain break overrides.
- **Why:** the AST forward declarations could be non-exported (`extern "C++"` in the purview), so those names stop being
  exported, as wanted.
- **Meanwhile:** every AST forward declaration is `SPP_EXP_CLS` in the purview (`SPP_AST_COMMON_FWD_DECL`, `use()`),
  redeclared in every module on the chain, and the defining module imported directly where bug 2 bites. A declaration
  that looks unused in a header may be one of these; diff against `HEAD` before removing any.
- **Status:** reproduced with standalone modules (bugs 1 and 2). Bug 2 is
  [PR 127346](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=127346) (filed 2026-09-11; UNCONFIRMED, unchanged since
  2026-09-15). **2026-11-10: bug 1 is fixed on GCC trunk** (17.0.0 20261018): with `GenericArgumentAst` dropped from
  `literal_ast.ixx`, the whole of `spp` builds and links under `-Werror` (in a scratch worktree). Bug 3 is not
  reported or reproduced. Not tried with GCC 16.2, which CI pins, so the redeclarations stay for now.
- **Check:** remove one of the redeclarations that exist only for bug 1 (e.g. `GenericArgumentAst` in
  `literal_ast.ixx`) and build with the current GCC, using the project's `-Wall -Wextra -Werror`; grep for
  `warning` as well as `error`. A standalone repro would need writing again.
- **When it lands:** turn the AST forward declarations into non-exported `extern "C++"` purview declarations, and drop
  the redeclarations that exist only for bug 1. For bug 1 alone: once CI's GCC has the fix (trunk does, 16.2 untested).
- **Last checked:** 2026-12-26 (PR 127346 unchanged, milestone 16.3; no GCC 16.3 yet. No build run; bug 1 last built
  2026-11-10, trunk 20261018).

## U3. GCC: `lookup_mark` ICE

- **Library:** GCC (`cp/tree.cc:2637`, `lookup_mark`).
- **Want:** no ICE ("internal compiler error: in lookup_mark") for (a) an unqualified call to a free function of the
  same module from a member function body, and (b) a friend function overloaded across modules.
- **Why:** calls could be written unqualified, and an overloaded function could be befriended.
- **Meanwhile:** such calls are fully qualified (`spp::analyse::scopes::PrecompiledTemplate` in `TypeRef::IsA`,
  `BindByName`/`ParamsOfGroup` in `TypeSymbol::AliasTargetId`, both in `symbols.cpp`); the `TypeKey` caches are public
  `_`-prefixed fields rather than befriended. If a tidy drops one of those qualifications and the build ICEs in
  `lookup_mark`, restore it.
- **Status:** not reduced to a standalone repro or reported, as far as the notes say. Since the 2026-10-06 renames
  the calls are `ParamsDeclaredBy`/`BindingsOfArgs` in `TypeSymbol::AliasTargetId`, and `PrecompiledTemplate` in
  `TypeRef::IsA`. **2026-11-10, GCC trunk 17.0.0 20261018:** half fixed. `AliasTargetId` builds unqualified;
  `IsA` still ICEs (`lookup_mark`, `cp/tree.cc:2638`), through ADL: `perform_koenig_lookup` ->
  `lookup_arg_dependent` -> `name_lookup::search_adl` -> `dedup`. Not tried with GCC 16.2 (CI's).
- **Check:** unqualify one of the calls above and build.
- **When it lands:** calls can drop their qualification where a style choice wants it.
- **Last checked:** 2026-12-26 (Bugzilla: still no report of this one. `name-lookup.cc` changed on trunk in 2026-12 for
  using-declarators and reflection only, going by the subjects. Build last run 2026-11-10, trunk 20261018).

## U4. GCC: "Bad file data" reading a compiled module cluster

- **Library:** GCC (C++ modules, reading `.gcm`).
- **Want:** no deterministic "failed to read compiled module cluster N: Bad file data" (and "failed to load pendings for
  'std::allocator'") for certain import graphs.
- **Why:** an interface could import what it needs rather than forward-declare around it.
- **Meanwhile:** a `use()` forward declaration instead of an interface import where only a pointer or reference is
  needed (`instance_key.ixx` and `CompNode`, 2026-10-02); AST-needing functions moved into a second TU
  (`substitution.cpp`, 2026-10-08).
- **Status:** not reduced or reported, as far as the notes say. **2026-11-10: gone on GCC trunk** (17.0.0 20261018):
  with the import added to `type_key.ixx` (the 2026-10-09 rename of `instance_key.ixx`), every importer compiles and
  `spp` links, with no "Bad file data". Not tried with GCC 16.2 (CI's), so the workarounds stay for now.
- **Check:** add `import spp.analyse.scopes.comp_key;` back to `type_key.ixx` and build.
- **When it lands:** the workarounds above can go back to plain imports, once CI's GCC is past it.
- **Last checked:** 2026-12-26 (125144, 125595 and 127598 all open and unchanged; no GCC 16.3 yet. Build last run
  2026-11-10).

## U5. clang: implicit destructor ICE in an importer

- **Library:** clang (codegen of an implicit destructor for a type from another module; stack
  `destroyCXXObject` -> `GetVTTParameter` -> `castFromDeclContext`).
- **Want:** an importer emitting an exported aggregate's implicit destructor does not segfault. Seen with clang 23.1.2
  on `PlaceAt` (`regions.ixx`, an aggregate holding an `Opt<Place>`) once `Place` gained a defaulted `<=>`.
- **Why:** special members could be left implicit.
- **Meanwhile:** `PlaceAt` declares all its special members and defines them `= default` in `regions.cpp`, inside
  `SPP_MOD_BEGIN`/`SPP_MOD_END`. The same stack on another `SPP_EXP_CLS` type gets the same fix.
- **Status:** a modules merge bug; GCC is fine. Not recorded as reported. **Still crashes with clang 23.1.5**
  (2026-11-10): with the copy, move, assignment and destructor left implicit (both constructors still out-of-line),
  four importers segfault on `PlaceAt::~PlaceAt` with the same stack: `symbols.cpp`, `defer_statement_ast.cpp`,
  `loop_control_flow_statement_ast.cpp`, `pattern_guard_ast.cpp`.
- **Likely fix (2026-12-26):** [#248767](https://github.com/llvm/llvm-project/pull/248767), "Touch members for dtor",
  merged to `main` (LLVM 24) on 2026-12-04; it closed #235320 and #246162, which have the same `GetVTTParameter` stack.
  The backport to `release/23.x`, [#254032](https://github.com/llvm/llvm-project/pull/254032), is open. Not tried on
  `PlaceAt`: do so with the first clang that has it.
- **Check:** with the clang tree (see the local clang coverage build), drop `PlaceAt`'s out-of-line special members and
  build `spp` with `ninja -k 0` (more than one importer crashes).
- **When it lands:** remove the out-of-line special members.
- **Last checked:** 2026-12-26 (PRs and issues only, no build: clang 23.1.8 does not have the fix. A similar crash
  through an array member, #253880, is still open).

## U6. MSVC STL: `std::string + std::string_view`

- **Library:** Microsoft STL (P2591, C++26).
- **Want:** `operator+` for `std::string` and `std::string_view`, as libstdc++ already has.
- **Why:** a `Str + StrView` chain builds on Windows without converting first.
- **Meanwhile:** convert the view first with `AsStr(StrView) -> Str` (in `semantic_error.cpp`; `Str(x)` would trip GCC's
  `-Wuseless-cast`), and keep macros that expand to a `+` chain (`INLINE_INFO` and friends) parenthesised.
- **Status:** not implemented: the MSVC STL's `main` still defines `__cpp_lib_string_view` as `201803L` (P2591 bumps
  it to `202403L`). Tracked as microsoft/STL#4515 (open since 2024-03-23, `cxx26`; a contributor started it in a fork
  on 2026-02-12, no upstream PR) (2026-11-25).
- **Check:** the MSVC STL changelog or status page for P2591, or a one-line test on the Windows runner.
- **When it lands:** `AsStr` at those splices can go (keep the macro parentheses).
- **Last checked:** 2026-12-26 (STL `main` still has `201803L`; on #4515 the contributor stepped down on 2026-12-05).

## U7. MSVC: inline bodies from a global module fragment, in importers

- **Library:** MSVC (seen with VS 18 / 14.51.36231, windows-2025 runner).
- **Want:** inline function bodies included in a module's GMF instantiate correctly in importers. Failed in CLI11's
  `StringTools_inl.hpp` (`iss >> word`): "`_Ok` uses undefined class `std::basic_istream<...>::sentry`".
- **Why:** third-party header-only code can stay header-only in its wrapper module.
- **Meanwhile:** `#define CLI11_COMPILE` in `../headers/wrappers/cli11.ixx` (declarations only), with
  `../sources/wrappers/cli11.cpp` compiling every `CLI/impl/*_inl.hpp` in a plain TU. CLI11's templates still instantiate
  in importers, so a sentry error from one of those would be this bug again.
- **Status:** began with a runner toolset update, not a change here. Not recorded as reported. VS 18.12 (MSVC 14.52,
  2026-11-10; on the windows-2025-vs2026 image from 20261116) handles "types first defined in the global module
  fragment more reliably" and fixes Developer Community 11100838 ("full-module builds with undefined class errors"),
  possibly this bug. Not yet tried (2026-11-25).
- **Check:** drop `CLI11_COMPILE` and the plain TU, and build on the Windows runner.
- **When it lands:** CLI11 can be included header-only again.
- **Last checked:** 2026-12-26 (not tried. The VS 2026 image is now on VS 18.13, but the MSVC lane still runs on
  `windows-2025`).

## U8. CMake: `vs_link_exe` and a leading `@`

- **Library:** CMake (`cmcmd.cxx`, `cmcmd::VisualStudioLink`).
- **Want:** `cmake -E vs_link_exe` not to read an argument beginning with `@` as an nmake response file. CMake's own
  `import std` library is `@cmake_cxx_std.lib`; it was read as a response file, expanded to nothing, and never linked,
  giving `LNK2019` for `std::strong_ordering::less` and the like.
- **Why:** archives could stay in the build root on Windows.
- **Meanwhile:** `set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")` under `if (MSVC)` in the root
  CMakeLists, and `-DCMAKE_ARCHIVE_OUTPUT_DIRECTORY=lib` in `install-small-libs.sh` for the dependency builds.
- **Status:** still present in CMake 4.4.0 through 4.4.5, 4.5.0 (2026-11-12), 4.5.1 (2026-11-19) and on `master`
  (2026-11-25): `cmcmd.cxx` exempts only `@CMakeFiles` and `@.o/`. Related: CMake #27109 (stop using `vs_link_exe`
  with recent toolchains, open since 2025-08-04), which alone would not fix it.
- **Check:** `cmcmd::VisualStudioLink` in the current CMake source, or the Windows build with the override removed.
- **When it lands:** remove the archive directory override (both places).
- **Last checked:** 2026-12-26 (CMake `master` source: still exempts only `@CMakeFiles` and `@.o`; 4.5.2, 2026-12-18, is
  the newest release).

## U11. ccache, sccache: caching GCC's C++20 module compiles

- **Library:** ccache (#1252, draft PR #1523) and sccache (#2630).
- **Want:** GCC compiles with `-fmodules-ts` cached, with the imported and produced `.gcm` files hashed and restored.
- **Why:** the GCC jobs build every TU with modules, so the compiler cache does nothing for them.
- **Meanwhile:** none needed for correctness. ccache 4.14.3 counts these compiles as unsupported and sccache 0.20.1
  refuses them, so they always compile fresh. The launcher stays on for GCC so a release that adds support takes effect.
- **Status:** ccache#1523 had GCC 14 caching working but stalled in 2026-02. Its author says the compilers need upstream
  patches first: their P1689 output leaves too much out. sccache#2630 has no PR. sccache#2516's author calls GCC's
  module handling "a mess" that needs an entirely different approach.
- **Check:** the ccache and sccache release notes for GCC module support, and ccache#1523 and sccache#2630. Confirm on
  CI: the ccache stats on a second GCC build should show hits rather than `unsupported_compiler_option`.
- **When it lands:** bump `[pin.ccache]`/`[pin.sccache]` and add `gcc` to setup-toolchain's compiler-cache condition
  (clang only since 2026-12-08). Before trusting it, check that a change to a module interface
  alone makes its importers miss: export `f(int)`, compile an importer through the cache, change it to
  `f(int, int = 0)`, rebuild the module and the importer, and `nm` must show the new mangling (`_ZW1m1fii`).
- **Last checked:** 2026-12-26 (ccache 4.14.4 and sccache 0.21.0 to 0.23.0 add nothing for GCC modules; #1523 and
  sccache#2630 untouched).

## U12. sccache: caching cl.exe's C++20 module compiles

- **Library:** sccache (#2629, PR #2934).
- **Want:** cl.exe module compiles (`/interface`, `/ifcOutput`, `/reference`, `@<file>.modmap`) cached, with the
  imported IFCs hashed.
- **Why:** the Windows MSVC jobs (x64 and, since 2026-11-08, arm64) get a 0% hit rate. The clang-cl job is already cached (sccache #2876, in 0.19.0).
- **Meanwhile:** none needed for correctness. sccache 0.20.1 refuses every cl.exe module flag, so these compile fresh.
  Do not move Windows to ccache: releases up to 4.14.3 cache MSVC module compiles and can return stale objects. 4.14.4
  (2026-11-30, ccache PR #1837) stops caching them, so it is safe but gains nothing.
- **Status:** PR #2934 opened 2026-10-23, still open, with no reviews (its only comment is Codecov's), last touched
  2026-11-09 (2026-11-25); not in 0.20.0 or 0.20.1, whose MSVC changes (a Windows preprocessor cache, `/showIncludes`
  on hits, clang-cl profiles) touch no module flag. `/headerUnit` would stay uncacheable. ccache#1837 (stop ccache
  caching MSVC module compiles) merged 2026-11-15 and is in 4.14.4.
- **Check:** the sccache release notes for #2934, then the MSVC job's sccache stats on a second build.
- **When it lands:** bump `[pin.sccache]`, add `msvc` to setup-toolchain's compiler-cache condition (clang only since
  2026-12-08), and confirm that a module-interface-only change makes importers miss.
- **Last checked:** 2026-12-26 (sccache 0.23.0, 2026-12-23, is the newest and does not have it. #2934 got its first
  review on 2026-12-19: changes asked for, clippy red on Windows).

## U13. LLVM: PC-relative EH pointers on m68k under PIC

- **Library:** LLVM (`TargetLoweringObjectFileELF::initialize`, `llvm/lib/CodeGen/TargetLoweringObjectFileImpl.cpp`).
- **Want:** a `case Triple::m68k` in its per-architecture switch, so a position-independent m68k build writes its
  personality, LSDA and type-info pointers PC-relative (through `DW.ref` for the personality), as x86, ppc, riscv,
  s390x, sparc and loongarch do.
- **Why:** with no case, m68k falls through to absolute pointers. The FFI unwind guard gives every function that calls
  `!ffi` a personality and an LSDA, so the PIE link fails under `-z text` ("read-only segment has dynamic
  relocations", from `R_68K_32` in `.eh_frame`).
- **Meanwhile:** `[binary.codegen] ffi_unwind_guard` (on by default) refuses m68k, naming the key
  (`TargetHasPcRelEhPointers` in `../sources/spp/codegen/llvm_harden_codegen.cpp`), and the m68k cross-codegen entry
  turns it off. m68k programs build without the guard: a foreign exception still aborts, without the named report.
- **Status (2026-10-24):** absent on trunk (`299c65b98b02`). A one-line fix and an `eh-pic-encoding.ll` test were
  written for an upstream PR, [llvm/llvm-project#235347](https://github.com/llvm/llvm-project/pull/235347), opened
  2026-10-24, merged 2026-10-25 as `62e4899157d6`. As of 2026-11-25 it is on `main` (LLVM 24) only: not on
  `release/23.x` nor in 23.1.6 (the newest release, 2026-11-17), and no backport (`/cherry-pick`) has been requested.
- **Check:** whether #235347 has merged and into which release; then
  `grep -n "case Triple::m68k" llvm/lib/CodeGen/TargetLoweringObjectFileImpl.cpp` in the installed LLVM's
  release branch, or emit m68k with the key on and `readelf -r spp.o` for `R_68K_32` in `.rela.eh_frame`.
- **When it lands:** once spp builds against an LLVM with the fix, delete `TargetHasPcRelEhPointers` and its refusal,
  drop `ffi_unwind_guard` from the m68k entry's `off` in `_cross_codegen.yaml`, and decide whether the key stays (S20.1
  had it keyless: it protects a language guarantee).
- **Last checked:** 2026-12-26 (on `main` only: not in the 23.1.8 source).

## U15. LLVM: SafeStack's canary check on MSVC

- **Library:** LLVM (`SafeStack::checkStackGuard`, `llvm/lib/CodeGen/SafeStack.cpp`).
- **Want:** the SafeStack pass checking a function's canary the way the target's stack protector does, so MSVC
  triples call `__security_check_cookie` (as `StackProtector` does through `getSSPStackGuardCheck`), not only
  `STACKPROTECTOR_CHECK_FAIL`.
- **Why:** SafeStack takes over the canary of every `ssp`/`sspstrong` function it splits, and its check always calls
  `__stack_chk_fail`, which MSVC triples do not have. With `[memory.stack] protect` and `split` both on, every protected
  function fails with "no libcall available for stackprotector check fail", and no object is written.
- **Meanwhile:** `CheckTargetSupport` in `../sources/spp/cli.cpp` refuses the pair on a target without
  `__stack_chk_fail` (`HasSafeStackCanary` in `../sources/spp/codegen/llvm_target.cpp`), naming both keys.
  The Windows lanes pass `off: memory.stack.split` (`pr.yaml`, `post_merge.yaml`), keeping the canary. (Whether sppc's unsafe stack works on
  Windows at all is open separately: sppc `PORTING.md` section 8.)
- **Status (2026-11-25):** unchanged on trunk: `checkStackGuard` still errors when `STACKPROTECTOR_CHECK_FAIL` is
  unsupported (#240445, 2026-11-10, now takes the `__stack_chk_fail` declaration from `RuntimeLibcallsInfo` but keeps
  the error; the file's other commits since 2026-11-01 do not touch it). No upstream issue found.
- **Check:** in `SafeStack.cpp`, whether `checkStackGuard` still errors when `STACKPROTECTOR_CHECK_FAIL` is
  unsupported; or `llc -mtriple=x86_64-pc-windows-msvc` on a function with `sspstrong safestack`.
- **When it lands:** delete `HasSafeStackCanary`/`TargetHasSafeStackCanary`, the refusal and its Todo, the two
  `TestTargetSupport` canary tests, and `memory.stack.split` from the Windows lanes' `off` in `pr.yaml` and
  `post_merge.yaml`.
- **Last checked:** 2026-12-26 (`checkStackGuard` on `main` still errors).

## U16. LLVM: AArch64 SLS thunks on Mach-O

- **Library:** LLVM (`SLSHardeningInserter::convertBLRToBL`, `llvm/lib/Target/AArch64/AArch64SLSHardening.cpp`).
- **Want:** the `bl` to an SLS indirect-call thunk naming the thunk by its mangled symbol, so on Mach-O it carries the
  `_` global prefix like the thunk's definition.
- **Why:** with `+harden-sls-blr` (and `+harden-sls-nocomdat`, as Mach-O needs), the thunk is an IR function emitted
  as `___llvm_slsblr_thunk_xN`, but the call site uses `Context.getOrCreateSymbol(ThunkName)`, the raw
  `__llvm_slsblr_thunk_xN`, which nothing defines. Every macOS arm64 link fails with "Undefined symbols ...
  \_\_llvm_slsblr_thunk_x10". clang's `-mharden-sls=blr` on Darwin hits the same. ELF is unaffected (no prefix). LLVM's
  SLS tests have no Darwin case.
- **Meanwhile:** `TargetHasSlsHardening` in `../sources/spp/codegen/llvm_harden_codegen.cpp` is false for AArch64
  Mach-O, so `[binary.codegen] sls` (on by default) is refused there, naming the key; the `retbr` half, which works,
  goes with it, since the key covers both. The macOS test calls pass `off: sls` (`pr.yaml`, `post_merge.yaml`).
- **Status (2026-11-10):** unchanged on trunk (`convertBLRToBL` still calls `Context.getOrCreateSymbol(ThunkName)`;
  the file's recent commits are inserter refactors, and no PR names the Mach-O thunk). Reproduce: `llc -mtriple=aarch64-apple-macos -filetype=obj` on a function doing `call void %p()` with `"target-features"="+harden-sls-blr,+harden-sls-nocomdat"`;
  `llvm-nm` shows `t ___llvm_slsblr_thunk_x0` and `U __llvm_slsblr_thunk_x0`. A fix is drafted in the local
  llvm-project working tree (2026-10-26, not yet a PR): `convertBLRToBL` takes the call's symbol from the thunk
  function (`MF.getTarget().getSymbol`) instead of `Context.getOrCreateSymbol(ThunkName)`, with the test
  `llvm/test/CodeGen/AArch64/speculation-hardening-sls-blr-macho.ll`. It fails on unpatched LLVM 23 and passes with
  the patch, alongside the 8 existing AArch64 SLS tests. Rechecked on `main` `98407454f4a9` (2026-11-10): applies
  cleanly, the new test plus all 8 SLS tests and `kcfi.ll`/`setjmp-bti.ll` pass, and the new test fails without the
  fix. Opened as [llvm/llvm-project#240915](https://github.com/llvm/llvm-project/pull/240915) (2026-11-10,
  branch `users/samg101-developer/apple-sls-fix`); it must merge before `release/24.x` branches (about mid-January
  2027\) to be in LLVM 24.
- **Check:** whether #240915 has merged and into which release; then the same `llc` + `llvm-nm`: one defined name, no
  `U` thunk.
- **When it lands:** restore the AArch64 Mach-O case in `TargetHasSlsHardening`, with `+harden-sls-nocomdat` added to
  its features on Mach-O again (Mach-O has no COMDATs), and drop `off: sls` from the macOS test calls.
- **Last checked:** 2026-12-26 (#240915 still open with no reviews or reviewers, and `main` unchanged. It needs a ping
  or a named reviewer to make the `release/24.x` cut).

## U17. qemu: `getsockopt` of `SO_RCVTIMEO`/`SO_SNDTIMEO` under linux-user

- **Library:** qemu (`do_getsockopt`, `linux-user/syscall.c`, the `get_timeout:` branch).
- **Want:** the NULL-`optval` special case there to test `!optval_addr`, as every other case that commit
  `08dc3e240fc0` ("linux-user: Allow getsockopt() with NULL optval address", first in 11.1.0) converted does.
- **Why:** with the inverted test, any `getsockopt` of a socket timeout with a real buffer succeeds, copies nothing and
  reports length 0. The cross-codegen job's unit-test step (`.github/scripts/test/cross-unit-tests.sh`) runs the
  standard library's tests under qemu for every qemu target, and
  `std::tst::net::{tcp,udp}::test_a_{read,write}_timeout_reads_back_as_it_was_set` fail there (550/554 on aarch64);
  on some targets they pass by luck, the buffer still holding the value just set (see
  `notes/ci/qemu-getsockopt-timeout-empty.md`).
- **Meanwhile:** CI's qemu-user is a static release of our fork, `SamG101-Developer/qemu` (`spp-patches`: qemu master
  plus this fix and U18-U19, rebased weekly by its Sync workflow; a `spp-*` tag builds and checks the release),
  pinned in `[pin.qemu-user]` and in sppc's `_build.yaml`. Under it the four tests pass.
- **Status (2026-11-25):** unchanged in qemu master (`6bf90d4f`) and in 11.2.0-rc1 (2026-11-18); 11.1.3 still the
  newest release. The fix is
  one character (`if (optval_addr)` to `if (!optval_addr)`, `Fixes: 08dc3e240fc0`, `Cc: qemu-stable`):
  `.triages/tickets/0003-linux-user-Fix-inverted-NULL-check-in-getsockopt-for-SO_RCVTIMEO.patch`, with the GitLab
  issue text in `.triages/tickets/qemu-getsockopt-timeout.md`. Carried in the fork; its Release build's check
  (`.github/spp/check-fixes.sh`) reads back `len=16` under the patched qemu-aarch64 (2026-10-26). Upstream
  issue not yet filed.
- **Fixed in master (2026-12-20):** `c49e2aa44a0e` drops the whole `if (optval_addr)` block, `Cc: qemu-stable`. No
  upstream issue is needed now. It is not the same change as our patch, which **no longer applies** (checked
  2026-12-26), so the fork's next weekly Sync fails at it until the patch is dropped from `spp-patches` by hand. The
  `spp-2026.12.21` release was built before the fix and still carries ours.
- **Check:** a guest program that sets `SO_RCVTIMEO` to 250 ms and reads it back gets optlen 16 and about 250000 us
  (not optlen 0) under qemu-user built from qemu master; or the four tests pass on every qemu target in the
  cross-codegen job.
- **When it lands:** drop the patch from the fork (see above). Once
  U17-U19 are all in a qemu release, retire the fork: move `[pin.qemu-user]` and sppc's `_build.yaml` back to Debian's
  newest `qemu-user` deb (restoring the Debian section of `refresh-pins.sh` and `install-qemu-linux.sh` from git
  history), and delete the notes.
- **Last checked:** 2026-12-26 (fixed in qemu master, not in a release: 11.1.4 and 11.2.0 still have the inverted test).

## U18. qemu: the ppc32 rt sigreturn CFA in the linux-user vDSO

- **Library:** qemu (`linux-user/ppc/vdso.S`, `__kernel_sigtramp_rt32`; `RT_SIGFRAME_ADJUST` in
  `linux-user/ppc/signal.c`).
- **Want:** the trampoline's CFA to include `RT_SIGFRAME_ADJUST`, the 16 bytes `setup_rt_frame()` puts the 32-bit rt
  sigframe above the dummy frame, as Linux does.
- **Why:** without it the CFA is `r1 + 384` while the mcontext is at `r1 + 400`, so any unwind out of a signal handler
  under qemu-ppc reads every register 16 bytes off: glibc's `backtrace()` crashes in the handler, and sppc's crash
  reporter never reaches the faulting frame. qemu-ppc64 is fine (its adjustment is 0). Since e34136d93059
  ("linux-user/ppc: Add vdso"), qemu 8.2.
- **Meanwhile:** carried in our qemu fork with U17, which CI uses; its Release check unwinds 6 frames out of a handler
  under the patched qemu-ppc (2026-10-26). sppc's `_sppc_bt_print` also prints the fault pc alone as `#0`
  when an unwinder never reaches it (`../sppc/.triages/notes/ci/qemu-ppc32-vdso-sigframe-cfa.md`).
- **Status (2026-11-25):** unchanged in qemu master (`6bf90d4f`) and 11.2.0-rc1 (`ppc/vdso.S` untouched since 2025-09).
  No upstream issue yet. The patch moves
  `RT_SIGFRAME_ADJUST` into `vdso-asmoffset.h` and adds it to the CFA (`Fixes: e34136d93059`, `Cc: qemu-stable`);
  `vdso-32.so` must be regenerated from it:
  `.triages/tickets/0001-linux-user-ppc-Include-RT_SIGFRAME_ADJUST-in-the-32-bit-rt-sigreturn-CFA.patch`, with the
  GitLab issue text in `.triages/tickets/qemu-ppc32-rt-sigreturn-cfa.md`. Upstream issue not yet filed.
- **Check:** the issue's `sigbt.c`, built with `powerpc-linux-gnu-gcc`, prints a backtrace through
  `__kernel_sigtramp_rt32` under qemu-ppc built from qemu master, instead of dying with SIGSEGV.
- **When it lands:** as U17. Then the sppc fallback can stay (it is right on any unwinder that stops short), but drop
  the sppc note.
- **Last checked:** 2026-12-26 (`ppc/vdso.S` and `signal.c` unchanged in qemu master and so in 11.2.0; upstream issue
  not yet filed).

## U19. qemu: the loongarch64 sigreturn CFA and return column in the linux-user vDSO

- **Library:** qemu (`linux-user/loongarch64/vdso.S`, `__vdso_rt_sigreturn`).
- **Want:** two riscv numbers copied into its CFI corrected: the CFA register 3 (`$sp`), not 2 (`$tp` on LoongArch; `sp`
  on riscv), and the return column 72, GCC's `DWARF_ALT_FRAME_RETURN_COLUMN` for LoongArch, not 64 (riscv's; on
  LoongArch it is `fcc0`, a 1-bit register).
- **Why:** the signal frame's CFA is taken from the thread pointer, so any unwind out of a signal handler under
  qemu-loongarch64 faults (glibc's `backtrace()`, libgcc's `_Unwind_Backtrace`). With only the CFA fixed, libgcc reads
  the return address through `_Unwind_GetGR` on column 64, which it sizes at one byte, and aborts
  (`libgcc/unwind-dw2.c`); glibc's fatal message goes to `/dev/tty`, so in CI the run just dies (exit 134). Since 00cc2934b2f0
  ("linux-user/loongarch64: Add vdso"), qemu 8.2.
- **Meanwhile:** carried in our qemu fork with U17, which CI uses. With the CFA alone, its Release check showed the
  abort above; with both halves (`vdso.so` rebuilt: llvm-dwarfdump shows return column 72, CFA `R3 +304`; binutils
  2.44's readelf stops at that CIE), it unwinds 7 frames out of a handler under the patched qemu-loongarch64
  (2026-10-26). sppc's crash reporter falls back to printing the fault pc, as for U18; its loongarch64 build is
  `required: false` in `../sppc/.github/workflows/_build.yaml`.
- **Status (2026-10-26):** reported as https://gitlab.com/qemu-project/qemu/-/work_items/4743 (2026-10-23, open).
  Still open on 2026-11-25, with one comment (last activity 2026-10-28); master (`6bf90d4f`) and 11.2.0-rc1 still
  have `.cfi_def_cfa 2` and `.cfi_return_column 64`. The issue proposes only the CFA half; the patch has both (`Resolves:` that issue, `Fixes: 00cc2934b2f0`,
  `Cc: qemu-stable`; `vdso.so` must be regenerated):
  `.triages/tickets/0002-linux-user-loongarch64-Use-sp-not-tp-for-the-sigreturn-CFA.patch`.
- **Check:** the issue's reproducer prints `backtrace: 7 frames` under qemu-loongarch64 built from qemu master; or
  the issue is closed by a commit.
- **When it lands:** as U17; then consider making sppc's loongarch64 build required again.
- **Last checked:** 2026-12-26 (issue 4743 still open, no activity since 2026-10-28; master still has `.cfi_def_cfa 2`
  and `.cfi_return_column 64`).

## U20. LLVM: ARMv5's sub-word `__sync_*` results are taken as zero-extended

- **Library:** LLVM's ARM backend (the libcalls it makes for atomics on a target with no atomic instructions), against
  libgcc's `libgcc/config/arm/linux-atomic.c`.
- **Want:** a 1- or 2-byte `__sync_val_compare_and_swap_N` (and the other sub-word `__sync_*`) result treated as libgcc
  returns it: sign-extended, as it declares them with `signed char` and `short` (lines 249-250), not zero-extended.
- **Why:** ARMv5 (`arm-linux-gnueabi`) has no atomic instructions, so LLVM lowers an atomic `i8` load to
  `__sync_val_compare_and_swap_1(p, 0, 0)` and compares the result as if zero-extended; libgcc hands back
  `0xffffffc8` for 200, so any byte of 128 or more misreads. `std::tst::threading::atomic:: test_an_atomic_of_a_narrower_width` fails on arm-linux-gnueabi (553/554). gcc's own callers agree with libgcc.
- **Meanwhile:** nothing; that one test stays red on arm-linux-gnueabi. A workaround was considered and not taken:
  sppc exporting zero-extending sub-word `__sync_*`, which, linked ahead of libgcc, would win.
- **Status (2026-10-27):** not reported. Reproduce with no spp: a C file doing
  `unsigned char a[4] = {200}; __sync_val_compare_and_swap(&a[0], 0, 0)`, built with `clang --target=armv5te-linux-gnueabi --sysroot=/usr/arm-linux-gnueabi -O1 -c`, linked with `arm-linux-gnueabi-gcc`, run
  under qemu-arm: it reads 4294967240; built with `arm-linux-gnueabi-gcc -march=armv5te` it reads 200.
  On trunk, llvm/llvm-project#238972 (merged 2026-11-04, LLVM 24) now marks the i8/i16 operands and results of the sized
  atomic libcalls `zeroext`, and lets callers rely on the extended result. If that covers the `__sync_*` calls, it
  writes the zero-extension assumption into the signature, so a fix would have to make it `signext` for ARM Linux. Not
  tried on trunk.
- **Check:** that reproducer reads 200 with the newest clang; or the test passes on arm-linux-gnueabi.
- **When it lands:** nothing to undo; the test goes green on the LLVM bump.
- **Last checked:** 2026-12-26 (still reads 4294967240 with clang 23.1.8; trunk not tried).

## U21. LLVM: m68k reaches data and calls through 16-bit relocations

- **Library:** LLVM's M68k backend.
- **Want:** 32-bit displacements (the 68020's `(bd,PC)` addressing, or a `GOT32`/`PLT32` sequence) where a 16-bit one
  cannot reach, at least for `-mcpu=M68020` and up, as gcc does.
- **Why:** LLVM addresses data and calls with `R_68K_PC16`, `R_68K_GOT16` and `R_68K_PLT16`, so a program whose text
  is larger than they reach does not link ("relocation truncated to fit"). Hello world links; the standard library's
  unit-test binary does not (11 relocations, with `-latomic` linked). Tried on the test binary's IR with `llc-23`:
  `-mcpu=M68020`, `-code-model=large` and `medium`, and `-relocation-model=static`; all leave the same 11.
- **Meanwhile:** the cross-codegen job's m68k unit-test step fails; its hello-world run still links and runs.
  Since our own jump tables (`b062ec24`, 2026-11-11), it stops before the link, on "could not allocate output register
  for constraint 'r'" (228 times, CI 2026-12-27). That one is ours to fix: `LowerToTable`
  (`../sources/spp/codegen/llvm_jump_tables.cpp`) passes its mask through an empty asm as an `i64` on every target, and
  LLVM's m68k takes `r` only up to 32 bits (`getRegForInlineAsmConstraint`). A pointer-sized mask would do. With
  `jump_table_bounds = false` the object is written, and the link fails as above.
  The missing `__atomic_*` functions it also hit are fixed in spp: the link adds `-latomic` when the object imports
  them (`ImportsAtomicLibcalls`, `../sources/spp/compiler/compiler_boot.cpp`).
- **Status (2026-11-25):** reported upstream as llvm/llvm-project#181481 (open since 2026-02-14, last comment
  2026-09-24); the 32-bit PC base-displacement mode it needs has MC support only (#200696, merged 2026-05-31, in LLVM
  23), no codegen; `-mxgot` PR #119803 open, idle since 2026-03-26. M68k trunk commits since 2026-11-10: one NFC
  warning fix (#245009).
- **Check:** `spp test --all-libs --target m68k-unknown-linux-gnu` links.
- **When it lands:** nothing to undo; the m68k unit-test step gets past the link on the LLVM bump, once the jump
  tables' mask is fixed too.
- **Last checked:** 2026-12-27 (link tried with LLVM 23 and `jump_table_bounds = false`: still "truncated to fit",
  `R_68K_GOT16`). Upstream last looked at 2026-12-26: #181481 and #119803 unchanged; the M68k commits since are the new
  pass manager port.

## U22. MSVC: a module implementation unit misses the interface's using-declarations

- **Library:** MSVC (VS 18 / 14.51.36231, windows-2025 runner). Developer Community 11179619.
- **Want:** a module implementation unit sees the non-exported `using ns::X;` declarations of its primary interface,
  as GCC and clang do.
- **Why:** `use(ns, X)` in an interface would then serve its `.cpp` too.
- **Meanwhile:** every module `.cpp` repeats the names it uses in a `use_alias` block, marked
  `MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL` (191 files). See `notes/ci/msvc-interface-names-not-inherited.md`.
- **Status (2026-11-08):** filed. Repro: `tickets/msvc-impl-unit-misses-interface-using-decl/`. Not in the VS
  18.12.0/18.12.1 fixed lists. The windows-2025-vs2026 image moved to VS 18.12 / MSVC 14.52 (image 20261116), not yet
  tried (2026-11-25).
- **Check:** `build.bat` in the repro folder prints `ok` with the runner's toolset.
- **When it lands:** the marked `use_alias` lines a `.cpp` only needs for its interface's names can go.
- **Last checked:** 2026-12-26 (not tried. The VS 2026 image is now on VS 18.13; the tickets render client-side, and the
  release notes do not name them).

## U23. MSVC: a template loses using-declared names when another module instantiates it

- **Library:** MSVC (VS 18 / 14.51.36231, windows-2025 runner). Developer Community 11179620. Possibly related:
  11164692 (a using-directive in a GMF header's template, lost in an importer).
- **Want:** a class or function template's non-dependent names, found through a non-exported `using ns::X;`, stay
  bound to the definition when another module instantiates it.
- **Why:** templates in interfaces could use the short names like the rest of the interface.
- **Meanwhile:** those names are qualified inside the templates, marked `MSVC_DEVCOM_11179620_TEMPLATE_USING_DECL`
  (`comp_time_intrinsics.ixx`, `inner_scope_ast.ixx`).
- **Status (2026-11-08):** filed. Repro: `tickets/msvc-template-instantiation-misses-using-decl/`. Neither 11179620
  nor 11164692 is in the VS 18.12.0/18.12.1 fixed lists. Not yet tried on MSVC 14.52 (image 20261116) (2026-11-25).
- **Check:** `build.bat` in the repro folder prints `ok` with the runner's toolset.
- **When it lands:** the marked qualifications can be shortened again.
- **Last checked:** 2026-12-26 (not tried. The VS 2026 image is now on VS 18.13; the tickets render client-side, and the
  release notes do not name them).

## U24. LLVM: `Module::renumberMetadataForAssembly()` before printing IR

- **Library:** LLVM 24 (release notes, "Changes to the LLVM IR").
- **Want:** `Module::renumberMetadataForAssembly()`, needed once LLVM 24 gives metadata persistent IDs: a client that
  calls `Module::print()` directly no longer gets the `!N` numbers renumbered for it.
- **Why:** without the call, the `.ll` artefacts keep valid IR but may number and order metadata differently, which
  makes before/after `out/llvm/**/*.ll` diffs noisy (`notes/build/spp-ir-diff-verification.md`).
- **Meanwhile:** nothing to do: LLVM 23 (23.1.6) has no such function and `print()` still renumbers.
- **Status (2026-11-25):** on `main` (`Module.h`, and LLVM 24's in-progress release notes); not in
  `/usr/lib/llvm-23/include/llvm/IR/Module.h` (23.1.6); no `release/24.x` branch yet.
- **Check:** `grep renumberMetadataForAssembly $(llvm-config --includedir)/llvm/IR/Module.h`.
- **When it lands:** on the LLVM 24 bump, call it on the module just before `print()` at both sites in
  `compiler_boot.cpp` (each module's `.ll`, and `lto.ll`).
- **Last checked:** 2026-12-26 (not in the installed 23.1.8; no `release/24.x` branch yet).

## U25. LLVM: `HasRunOnLoopT` out of an anonymous namespace

- **Library:** LLVM (`llvm/include/llvm/Transforms/Scalar/LoopPassManager.h`), llvm/llvm-project#233326 (ours).
- **Want:** `HasRunOnLoopT` in a named namespace, so `is_detected` no longer exposes a TU-local entity: a hard error
  in GCC for any module whose GMF includes `PassBuilder.h` (clang accepts it).
- **Why:** the plain LLVM TUs (`sources/spp/codegen/llvm_passes/llvm_pass_*.cpp`) can become modules that
  `import llvm`.
- **Meanwhile:** they stay plain TUs that `#include` LLVM (`notes/toolchain/llvm-passes-plain-tu.md`).
- **Status (2026-11-25):** merged 2026-11-09 (`57b56d421e97`, moved to `namespace detail`), so in LLVM 24; not on
  `release/23.x` (no backport; the 23.1.6 header is unchanged).
  A probe module with every LLVM header those TUs include and the pass code they write builds cleanly on GCC trunk
  with the patch applied, so nothing else in those headers needs the same change (MSVC, and LLVM 24's own headers,
  not tried).
- **Check:** `grep -n 'namespace detail' $(llvm-config --includedir)/llvm/Transforms/Scalar/LoopPassManager.h` above
  `HasRunOnLoopT`.
- **When it lands:** on the LLVM 24 bump, turn the four plain TUs into modules, exporting what they need from
  `headers/wrappers/llvm.ixx`. Then type `llvm_passes.hpp`'s four `void*` functions (`llvm::Module &`,
  `llvm::TargetMachine *`) and drop the `ApplyCfiCoroTypes` lambda in `compiler_link.cpp`, which clears the last
  Sonar S5008 issues. Fold `llvm_pass_large_aggregates.cpp`'s `EntryAlloca` into an `LlvmEntryAlloca(llvm::Function&, ..)` overload in `llvm_alloca`, used by it and the AIR pass's `DeferChecks` (its Todo).
- **Last checked:** 2026-12-26 (not in the 23.1.8 source; no `release/24.x` branch yet).

## U26. LLVM: the KCFI type id on Mach-O

- **Library:** LLVM (`AsmPrinter::emitKCFITypeId`, `llvm/lib/CodeGen/AsmPrinter/AsmPrinter.cpp`), llvm/llvm-project#241037
  (ours).
- **Want:** the type id emitted through `emitFunctionPrefix`, as prefix data is, so on subsections-via-symbols targets
  it gets a linker-private label and the function becomes an `.alt_entry` of it.
- **Why:** the bare word before the function belongs to the previous function's atom, so ld64 moving that atom (a
  cold function; an order file or `-dead_strip` would too) separates every typed function from its hash and the
  KCFI check at an indirect call traps (`brk #0x8229`). clang's `-fsanitize=kcfi` on Darwin has the same exposure.
  X86 overrides `emitKCFITypeId` and is not covered. Details: `notes/codegen/kcfi-cold-functions-on-macho.md`.
- **Meanwhile:** `codegen::FinishCfi` (`../sources/spp/codegen/llvm_cfi.cpp`) gives each typed definition an `i32 0`
  of prefix data on Mach-O, so LLVM's prefix path labels the atom; 4 bytes per typed function.
- **Status (2026-11-10):** unchanged on `main` `814ab0edd50c`. Reproduce: `llc -mtriple=arm64-apple-macosx -filetype=obj` on a `cold` function followed by one with `!kcfi_type`; the hash word lands inside the cold
  function's atom and the typed function has no `AltEntry` flag. A patch with the test
  `llvm/test/CodeGen/AArch64/kcfi-macho.ll` is drafted (applies cleanly to `814ab0edd50c`, `clang-format` clean); its
  checks were validated against stock `llc-23` output for the equivalent prefix-data IR, and fail on stock `llc`, but
  the patched `llc` itself has not been built. Opened as
  [llvm/llvm-project#241037](https://github.com/llvm/llvm-project/pull/241037) (2026-11-10, branch
  `users/samg101-developer/kcfi-macho-alt-entry` on the fork); it must merge before `release/24.x` branches (about
  mid-January 2027) to be in LLVM 24.
- **Check:** whether #241037 has merged and into which release; then the reproduction above shows an `ltmpN` label, the hash, and `.alt_entry`.
- **When it lands:** on the bump to the first LLVM that has it (Homebrew's, on macOS), drop the `anchor_types` prefix
  data from `FinishCfi`.
- **Last checked:** 2026-12-26 (#241037 still open with no reviews or reviewers, and `emitKCFITypeId` on `main`
  unchanged. It needs a ping or a named reviewer to make the mid-January cutoff).

## U27. LLVM: a SafeStack pointer accessor on Windows

- **Library:** LLVM (`llvm/include/llvm/IR/RuntimeLibcalls.td`, `isSafeStackPointerAddress`;
  `TargetLoweringBase::getSafeStackPointerLocation`). The root cause is PE/COFF itself: a DLL cannot export a
  thread-local variable (`__declspec(dllimport)` on a `__declspec(thread)` variable is an error), which only a Windows
  loader change could lift: Microsoft Developer Community
  [11181499](https://developercommunity.visualstudio.com/t/DLL-linker-should-support-exporting-__de/11181499).
- **Want:** the `__safestack_pointer_address` libcall (a function returning the address of the current thread's unsafe
  stack pointer) available on Windows triples, so SafeStack calls it instead of naming the thread-local
  `__safestack_unsafe_stack_ptr`.
- **Why:** sppc is a DLL on Windows, so the thread-local `__safestack_unsafe_stack_ptr` it defines cannot be imported by
  the program, and the name LLVM emits is undefined at `lld-link`. Windows therefore has no split stack
  (`[memory.stack] split`), and on Windows AArch64 none of the `pac_ret` fallback that rests on it. An accessor is an
  ordinary function, which a DLL can export. The same limit applies to any other thread-local that compiled code would
  need to read out of sppc. Details: `notes/codegen/link-flags-per-object-format.md`.
- **Meanwhile:** `codegen::DoesTargetSupportSafeStack` (`../sources/spp/codegen/llvm_support.cpp`) returns false for
  any Windows triple, so `CheckTargetSupport` (`../sources/spp/utils/features.cpp`) leaves the default `split` out and
  refuses an explicit `split = true`. sppc's `_sppc_export` (`sppc/headers/sppc/macros.h`) documents the limit.
- **Status (2026-11-11):** `isSafeStackPointerAddress` is `(AArch64 | ARM | Thumb | X86) and Android` on `main`
  `4479eb614a66`. The hidden `-safestack-use-pointer-address` option forces the accessor, but still needs the libcall,
  so on Windows it gives "no location available for safestack pointer address". No LLVM issue or patch known. On the
  root cause, Developer Community
  [11181499](https://developercommunity.visualstudio.com/t/DLL-linker-should-support-exporting-__de/11181499) asks for
  DLLs to export thread-locals (linked here 2026-11-11); expect "by design" or a redirect to Feedback Hub.
- **Check:** whether Developer Community 11181499 has been answered, forwarded or closed. For LLVM:
  `llvm::RTLIB::RuntimeLibcallsInfo(triple).getSupportedLibcallImpl("__safestack_pointer_address")` is not
  `Unsupported` for `x86_64-pc-windows-msvc`; or `llc -mtriple=x86_64-pc-windows-msvc` on a `safestack` function
  with an array alloca calls `__safestack_pointer_address`.
- **When it lands:** export `__safestack_pointer_address` from sppc (returning `&__safestack_unsafe_stack_ptr`), drop
  the Windows early return from `DoesTargetSupportSafeStack`, and check whether the accessor or the thread-local is
  chosen (the accessor wins in `getSafeStackPointerLocation` once available). Then run the Windows STL conformance lane
  with the default `split`. Alternative without LLVM: link sppc statically on Windows.
- **Last checked:** 2026-12-26 (`isSafeStackPointerAddress` on `main` still Android only; Developer Community 11181499
  not readable without a browser).

## U28. GCC, clang, MSVC: language linkage for templates (P2243R0) (long term)

- **Library:** the C++ standard, [P2243R0](https://wg21.link/P2243R0) (Herring, Tong; resolves CWG1463), accepted for
  C++29 as a Defect Report, so it applies to earlier `-std` modes too. Then each compiler that builds spp: GCC
  [PR 125823](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=125823) (under the C++29 meta-bug 125821), clang's C++2d
  status table, MSVC.
- **Want:** templates allowed inside `extern "C"`. The paper deletes the `[temp.pre]` rule that "a template, an explicit
  specialization, and a partial specialization shall not have C language linkage", so these become valid:
  `extern "C" template<class T> void del(void *p) { delete static_cast<T*>(p); }` (a function template whose
  specializations have C-linkage function *types*), and `extern "C" template<class T> using getter = void(*)(T);` (a
  dependent C-linkage callback type, which deduction can see through).
- **Why:** speculative, nothing waits on it yet. It could let a C++ layer give S++'s `!ffi` generic, typed C callbacks
  (one trampoline template instead of a hand-written function per type) and bind C++ libraries through templated
  C-ABI shims. Note the limit: only the function *type* gets C linkage. Specializations still have no unmangled C
  names, so an `!ffi` `symbol` cannot name one; a shim still has to export a plain `extern "C"` function or pass the
  specialization's address.
- **Meanwhile:** nothing uses it. Without it, one writes a non-dependent `extern "C" typedef void deleter(void*);`
  and declares `template<class> deleter del;`, or a separate `extern "C"` function per type. In practice GCC and clang
  ignore language linkage on function types (CWG1555), so the paper changes little beyond lifting the error.
- **Status (2026-11-25):** accepted as a DR (cplusplus/papers #2533 closed 2026-07-14, plenary-approved, C++29). GCC PR
  125823 is NEW, version 17.0, no milestone, patch or assignee; its only comment (2026-06-16) records the DR, and it
  links PR 122888, where clang warns about gccrs's `extern "C"` declarations returning `FFIVec<Piece>`. clang's
  `cxx_status.html` on `main` `c74ad751117c` lists P2243R0 as "No" and CWG1463 (`extern "C"` alias templates) as
  "Unknown"; no llvm-project issue or PR mentions it. MSVC's conformance table (2026-09-01) does not list it.
- **Check:** PR 125823's status and target milestone (Bugzilla's web page blocks scripts; the REST API at
  `https://gcc.gnu.org/bugzilla/rest/bug/125823` works); the P2243R0 row in clang's `clang/www/cxx_status.html`; MSVC's
  C++ conformance table on Microsoft Learn. Quick test: `extern "C" template<class T> void del(void *p);` compiles.
- **When it lands:** once GCC, clang and MSVC at the versions CI uses all accept it, decide whether the FFI design wants
  it (the C++-library binding or generic callbacks above), and write that up as a next-steps item first.
- **Last checked:** 2026-12-26 (PR 125823 still NEW; clang's `cxx_status` still says "No"; MSVC's conformance page does
  not mention it).

## U29. LLVM: SafeStack keeps a moved variable's debug location a frame slot

- **Library:** LLVM (`llvm/lib/CodeGen/SafeStack.cpp`, which rewrites each moved alloca's `#dbg_declare` with
  `replaceDbgDeclare` onto the unsafe stack pointer plus an offset; FastISel and SelectionDAG then lower a declaration
  whose address is not a static alloca to a `DBG_VALUE`).
- **Want:** a variable SafeStack moves to the unsafe stack described by one location for the whole function (as a
  static alloca's declaration is, a frame-index entry), not tracked instruction by instruction.
- **Why:** with full debug info (`[binary.debug] info = "full"`, the dev default) and `[memory.stack] split` (on by
  default on Linux), every moved variable becomes a `DBG_VALUE` on the register holding the base pointer. Once that
  register is reused, a debugger shows the variable as optimised out, even at dev (a `Vec` in an ordinary function,
  2026-11-12). And the back end's history and location-list machinery (`calculateDbgEntityHistory`, `buildLocationList`, a label before each instruction) scales with them. On
  `check-intrinsics`' largest program (one function, 31,066 declarations after always-inlining) object emission went
  from 0.9 s to 9.7 s and peak memory from 1.8 GB to 3.5 GB; with `split = false` full debug info costs nothing
  measurable (0.73 s, 1.83 GB). Clang with `-fsanitize=safe-stack -O0 -g` takes the same path.
- **Meanwhile:** `spp build --for-debugger` (`features::LeaveOutForDebugger`) leaves the split stack out unless
  spp.toml sets it, and spp-idea's Debug builds with it, so the IDE shows every variable. An ordinary program pays
  little for the cost side (`./project` at dev: 3.8 s against 3.4 s, 9 MB more at peak).
  `tests/codegen/check-intrinsics.sh` builds its programs with `info = "lines"`, as four at once ran WSL out of memory.
- **Status (2026-11-12):** found by profiling (`perf`, with `kernel.perf_event_paranoid=1`). Patch open upstream:
  https://github.com/llvm/llvm-project/pull/242016 (from `users/samg101-developer/safestack-debug-loc`): SafeStack stores the base pointer in a slot on
  the regular stack, made with or without debug info so `-g` does not change the code, and anchors each declaration
  on it with `DW_OP_deref` and the offset, which stays a frame-index location.
- **Also `#dbg_value`s (2026-11-12):** a binding that can be moved is now described by `#dbg_value`s of its slot (B3,
  so a move can end it). SafeStack rewrites those with `replaceDbgValueForAlloca` onto the base pointer's SSA value
  (`SafeStack.cpp`, beside the patched `replaceDbgDeclare` calls), so under the split stack they read wrong:
  garbage before the value is given, not available while it is held (a `Vec` at dev without `--for-debugger`). At
  `-O0` the spilled base pointer's slot was even used as the pointer itself (`RSP+8, -24, deref`), a wrong address.
  The patch now anchors them on the same slot too (`replaceDbgValueForAlloca` gains a `DIExprFlags` argument,
  `DerefBefore`): `RSP+112, deref, -24`, checked on the move probe's IR (2026-11-12).
- **Check:** an LLVM issue or patch about SafeStack and debug locations; or build `check-intrinsics`' `float-F128`
  program at dev with full debug info and compare `emit-object` (`--emit-stats`) with and without `split`.
- **When it lands:** drop `info = "lines"` from `check-intrinsics.sh`, and `--for-debugger` with
  `LeaveOutForDebugger` (and spp-idea's use of it), once the LLVM release spp builds against has it.
- **Last checked:** 2026-12-26 (#242016 still a draft with no reviews. It needs taking out of draft to be reviewed).

## U32. MSVC STL: `std::optional<T&>`

- **Library:** Microsoft STL (P2988R12, C++26).
- **Want:** `std::optional<T&>`, as libstdc++ (GCC 16, `__cpp_lib_optional` `202506L`) and libc++ 22 already have.
- **Why:** `Opt<T&>` / `Opt<T const&>` for parameters that may be absent, in place of nullable pointers, on every lane
  from the standard library.
- **Meanwhile:** `Opt` and `Expected` in `utils/types.ixx` alias bemanproject's `beman::optional::optional` (the P2988
  reference implementation) and `beman::expected::expected` (which also has `expected<T&, E>`) on every lane, through
  the `beman` wrapper module (`headers/wrappers/beman.ixx`); both are `[[library]]` pins in `.github/dependencies.toml`.
  `beman.ixx` also declares the standard's `optional(T) -> optional<T>` deduction guide, which beman's header lacks
  (only ever in a synopsis comment, removed in `f858d49`, 2024-08), so `Opt(x)` deduces. `Nullopt` is spp's own
  `NulloptT`, converting to both `Opt<T>` and `std::optional<T>`; `FromStd`/`ToStd` convert values at library boundaries.
- **Status:** not implemented: the MSVC STL's `main` still defines `__cpp_lib_optional` as `202110L`. Tracked as
  microsoft/STL#5607 (open) (2026-12-18).
- **Check:** `__cpp_lib_optional` in the MSVC STL's `stl/inc/yvals_core.h` on `main` (`202506L` once it lands), or
  `gh search issues P2988 --repo microsoft/STL`.
- **When it lands:** alias `Opt`/`Nullopt` back to `std::optional`/`std::nullopt`, drop the optional half of
  `beman.ixx` (its deduction guide with it) and the `beman.optional` pin; `NulloptT`'s `Opt<T>` conversion and
  `FromStd`/`ToStd` become redundant. `Expected` stays on beman while `expected<T&, E>` is in use: the standard
  has no reference `expected`.
- **Last checked:** 2026-12-26 (STL `main` still has `202110L`; #5607 open).

### U33. LLVM: ConstraintElimination facts from post-increment latch exits

- **Library:** LLVM, `llvm/lib/Transforms/Scalar/ConstraintElimination.cpp` (`State::addInfoForInductions`).
- **Want:** an induction fact (`iv u< n`) from a rotated loop's latch exit on the post-increment (`iv + 1 == n`), so
  a check of `iv` against `n` in an early-exit block folds.
- **Why:** a search loop that returns its index (`Opt[USize]`) leaves the caller's bounds check on that index
  (`xs[i]` after `find`) in place, though `i < len` holds on the only path to it.
- **Meanwhile:** nothing; the check stays (one compare and a cold branch).
- **Status:** upstream main has latch and post-increment facts (#226297, 2026-10-08, and later), with tests in
  `llvm/test/Transforms/ConstraintElimination/induction-condition-in-loop-exit*.ll`. Debian's 23.1.8 fails both
  `induction-condition-in-loop-exit-latch-counted.ll` and `-postinc.ll`, so they are not in 23.x. Upstream's tests use
  constant bounds; a symbolic bound guarded by `n != 0` is not confirmed (2026-12-20).
- **Check:** run those two tests through the installed `opt` and `FileCheck`, then the reduced loop (start 0, guard
  `n == 0` to the exit, latch `icmp eq (add nuw %iv, 1), %n`, early exit checking `icmp ult %iv, %n`) through
  `opt -passes=constraint-elimination`.
- **When it lands:** rebuild the variant repro (`sum_opt` in the O13 work) and check the bounds check is gone. This
  needs the variant phi split per field first (\[[variant-phis-hide-pointer-payloads]\]): through a whole-variant phi
  the checked index is an `extractvalue`, not the induction variable, so no induction fact reaches it.
- **Last checked:** 2026-12-26 (both tests still fail with 23.1.8).

## U34. LLVM: `llvm.convert.{to,from}.arbitrary.fp` crash on RISC-V, LoongArch and soft-float targets

- **Library:** LLVM's SelectionDAG (`LegalizeFloatTypes.cpp`) and the RISC-V and LoongArch backends.
- **Want:** both intrinsics lowered for scalars on every target.
- **Why:** they are the direct form of an `F8` conversion.
- **Meanwhile:** `EmitF8Decode` and `EmitF8Encode` (`../sources/spp/codegen/llvm_fn_impls.cpp`) build the conversion
  from integer operations on every target. The same IR matched llvm's x86-64 lowering on all 2^32 `f32` encodes and
  all 256 decodes (2026-12-25).
- **Status (2026-12-25):** not reported. With stock `llc` 23.1.8, `float` to and from `Float8E4M3FN` divides by zero in
  `RISCVTargetLowering::lowerToScalableOp` (riscv64), segfaults in `BuildVectorSDNode::getSplatValue` (loongarch64),
  and stops with "Do not know how to soften this operator's operand!" (arm-linux-gnueabi, m68k). A TODO in
  `LegalizeFloatTypes.cpp` names the softening gap.
- **Check:** `llc -mtriple=<t>` on a function that only calls
  `@llvm.convert.to.arbitrary.fp.i8.f32(float %x, metadata !"Float8E4M3FN", metadata !"round.tonearest", i1 true)`.
- **When it lands:** nothing has to change; the intrinsics could replace the integer form.
- **Last checked:** 2026-12-26 (`llc` 23.1.8 still fails on riscv64, loongarch64, arm-linux-gnueabi and m68k; the
  softening TODO is still on `main`).

## U35. LLVM: the C ABI library (`llvm/ABI`) on more targets

- **Library:** LLVM (`llvm/include/llvm/ABI/TargetInfo.h`, `llvm/lib/ABI/Targets/`).
- **Want:** how C passes and returns each struct, worked out by LLVM for every target the compiler builds for.
- **Why:** it would replace our own rules, one function per target family, with the ones clang is moving to.
- **Meanwhile:** `PassCStruct` and the `Pass*` functions it picks from (`../sources/spp/codegen/llvm_abi.cpp`), checked
  against each target's C compiler by `../tests/codegen/check-ffi-abi.sh`.
- **Status (2026-12-26):** the installed 23 has x86-64 and BPF. `main` at `12957a71fd70` (2026-11-12) adds AArch64
  (`a3689eda09bb`, 2026-10-19; Windows' float rule `5dc0eccc8173`, 2026-11-09), AMDGPU and SPIR-V. Its x86-64 marks
  Darwin as not supported. Nothing for the other CPU targets. Read only: we have not built against it.
- **Check:** `ls llvm/lib/ABI/Targets`, and the `create*TargetInfo` functions in `TargetInfo.h`.
- **When it lands:** look again on the LLVM 24 bump. It can go in behind `PassCStruct` a target at a time, judged by
  `check-ffi-abi.sh`, but takes its own type descriptions, so weigh that translation against the rules it removes.
- **Last checked:** 2026-12-26 (`main` still has the same five targets: AArch64, AMDGPU, BPF, SPIR-V and x86-64).

## Resolved

- **ccache-action `append-timestamp: false`** (was U9: `restore.ts` read the input as a string, so `"false"` was truthy
  and a trailing `-` was still appended to the key). Fixed by PR #450, merged 2026-12-04, released in v1.2.27 the same
  day. CI still pins v1.2.26 and uses the default timestamped keys. Turning timestamps off is possible from v1.2.27;
  `prune-caches.sh`'s segment count (`:3`) must change with the key shape (see \[[ccache-action-key-quirks]\]).
- **GCC PR 127395** (was U31: a braced scalar `constexpr` local in a template, `static constexpr auto c = std::size_t{1};`, ICEd in `verify_ctor_sanity` on GCC 17 trunk since r17-4199). Fixed on trunk by r17-7571
  (`75ba55dfc03`, 2026-12-14), the PR126811 rework; closed FIXED 2026-12-16. GCC 16 never had it. A trunk build older
  than that still ICEs, including `/usr/local/gcc-dev` (2026-11-25) until it is rebuilt (see
  \[[gcc17-braced-scalar-constexpr-ice]\]).
- **Neargye/semver `std::hash<version>` under GCC 17** (was U30: the braced scalar `constexpr` local hit U31, so no TU
  including `semver.hpp` compiled on GCC 17 trunk). PR #65 merged 2026-12-13 as `ec739f95`, the same tree as the fork's
  `9b17c8c4`; `.github/dependencies.toml` pins upstream at `ec739f95` since 2026-12-15. The fork is gone, which broke
  the clang lanes' cold library installs until the pin moved.
- **A current GCC for the runner images** (was U10: `ppa:ubuntu-toolchain-r/test` only had a pre-PR125768 gcc-16
  snapshot, so CI took GCC 16.2 from Homebrew, with its binutils and a specs-file strip, and the Clang lanes borrowed
  its libstdc++ through a `clang.cfg`). The stable `ppa:ubuntu-toolchain-r/ppa` published gcc-16 `16.2.0-8ubuntu1~26.04`
  for resolute (amd64, arm64) on 2026-12-05; on 2026-12-08 CI moved to `ubuntu-26.04` and `install-gcc-linux.sh` to
  that PPA, and every Homebrew piece on Linux went (see \[[ci-gcc-from-ppa]\]).
- **CMake `import std` with clang-cl and the MSVC STL** (was U14: CMake 4.4 accepted only libc++ and libstdc++ for
  Clang, so `CXX_MODULE_STD` failed to configure for clang-cl). Fixed by commit `1610aa22f4` (closes CMake #26761),
  released in 4.5.0 (2026-11-12); `[pin.cmake]` is 4.5.1 with `lukka/get-cmake` v4.5.1 since 2026-11-25 (the RC pin
  already got the lane compiling, 2026-11-18). The `windows clang-cl` lane stays `advisory: true`: the `std::apply`
  mangling crash (\[[clang-cl-std-apply-mangling-crash]\]) is gone since 2026-12-04, and it builds without sccache since
  2026-12-08 (\[[sccache-expands-response-files]\]). Once it is green, drop `advisory: true` and "(advisory)" from its
  name in `pr.yaml`, and consider adding it to `ci-success`.
- **GCC PR 127228** (libstdc++ `basic_string::_M_create` writing back the rounded capacity, which broke old-ABI inline
  callers in the prebuilt LLVM archives: padded intrinsic names, over-long triples, coroutine passes missing
  `llvm.coro.suspend`). Fixed by libstdc++ commit 8ba83d3dab2, in the local GCC since 2026-10-18. Its workarounds were
  removed then; `AssertIntrinsicNamingIsSound` stays as a start-up canary.

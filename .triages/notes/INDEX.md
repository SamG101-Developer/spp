# Project notes

Paths are relative to this folder. Read a note before relying on its one-line summary.

## Conventions
- [Prefer proper fixes](conventions/prefer-proper-fixes.md) — map every path to the crash, fix at the one root they share, unit test each path; 2-3 bugs of a family: find the deeper cause
- [Add tests even if failing](conventions/add-tests-even-if-failing.md) — red tests for known bugs wanted, plus a Todo at the site
- [Code reduction means functions](conventions/code-reduction-means-functions.md) — remove dead/duplicate fns; not macros; single-use utils stay (de-bloat ASTs)
- [Split at natural seams](conventions/split-functions-at-natural-seams.md) — no line target; private if one AST uses it, else utils/codegen module; dedupe siblings
- [Internal fns: static top block](conventions/internal-functions-static-top-block.md) — one ns block at the top of static decls (types in namespace {}); defs below as ns::Name at the margin
- [Symmetry levels up](conventions/symmetry-levels-up.md) — make the worse of a pair match the better
- [Type/comp symmetry helpers](conventions/type-comp-symmetry-helpers.md) — comp generics mirror type generics; shared helpers
- [Switch impls off TypeAst](conventions/switch-impls-off-typeast.md) — analysis/codegen move to symbols/TypeRef; big rewrites OK
- [IR emission lives in codegen](conventions/ir-emission-lives-in-codegen.md) — analyse/ plans, codegen/ emits; analyse imports only llvm_size, llvm_target, llvm_sym_info
- [Naming abbreviations](conventions/spp-naming-abbreviations.md) — Gn/Fn/Cls..., Get/Find/FindOrMake/Read/Of/View verbs
- [Stage names](conventions/stage-names.md) — Analyse, CheckMemory, CodeGen, .. since 2026-12-30; the table for the old numbers (Stage 7 = Analyse)
- [Query names](conventions/query-names.md) — on demand: QueryX reads, _AnalyseX works, _XPart records (was AskX, AnalyseAhead); QueryCompTime keeps nothing
- [Identity renames 2026-10-06](conventions/identity-renames-2026-10-06.md) — old→new names map (TypeKey, CompKey, Stamp*, ...)
- [Terse comments, none in config](conventions/terse-comments-in-config.md) — no comments in config; brief in scripts
- [Comments wrap at 80](conventions/comments-wrap-at-80.md) — comments and docstrings at 80 columns, code lines at 120
- [LF line endings only](conventions/lf-line-endings.md) — CRLF breaks git hooks; check `git ls-files --eol`
- [spellchecker:disable-line](conventions/spellchecker-disable-line.md) — deliberate typos take the line marker; typos + codespell skip it
- [Map/Set, never std::unordered](conventions/spp-map-set-not-std-unordered.md) — Map/Set default, StableMap/Set if addresses escape
- [types.ixx: aliases not wrappers](conventions/dead-code-sweep-skip-types.md) — Vec is a std::vector alias (N0.1); Opt, Path, Arr, Span, Func, FuncRef aliases (N0.2-3)
- [import std, not STL headers](conventions/import-std-not-stl-headers.md) — no STL includes in a GMF for std facilities
- [Spelled compares OK off hot path](conventions/spelled-compares-ok-off-hot-path.md) — one-place "self"/"T" checks stay; N2.1/N2.3 struck
- [Interned ids over spelling](conventions/interned-ids-over-spelling.md) — type-system work keys/compares names by NameId (types too, since 3.6); strings only for real text
- [[CHECKED] markers are the maintainer's](conventions/checked-markers-are-sams.md) — never add one; removing or folding a marked function is fine
- [Check newer than apt](conventions/check-newer-than-apt.md) — any apt/brew-installed tool: compare upstream latest, pin if newer
- [genex, not std::ranges](conventions/genex-not-std-ranges.md) — range algorithms via genex; add `import genex;`
- [CI name casing](conventions/ci-name-casing.md) — Title Case workflows/jobs/matrix labels, sentence-case steps, kebab ids
- [Normalised platform macros](conventions/use-normalised-platform-macros.md) — `#if SPP_COMPILER_MSVC` from macros-platforms.hpp, never raw _MSC_VER
- [Env vars are registered](conventions/env-vars-registered.md) — SPP_ names live in utils/env.cpp, CI's are SPP_CI_; anything else stops spp at startup
- [sys:: names vs C macros](conventions/sys-names-vs-c-macros.md) — a macro-named sys:: export breaks where the C header is included (gtest); #undef there
- [Shell through utils::shell](conventions/shell-through-utils-shell.md) — shell::Run/Quote, and shell::Find* for programs on PATH; why cmd /c needs an outer pair of quotes
- [and/or/not, not &&/||/!](conventions/alternative-operator-keywords.md) — keyword logical ops; Sonar S3659 ignored; clang-tidy readability-operators-representation enforces
- [Enums over strings](conventions/enums-over-strings.md) — fields and params hold the enum; convert once where a user writes it; "any" is Opt<Enum>
- [References, Opt<T&>, not pointers](conventions/references-and-opt-refs-not-pointers.md) — borrowed params: T & by default, Opt<T&>/Opt<T const&> if absent allowed; raw pointers for LLVM types
- [Triage docs aren't staged](conventions/triage-docs-not-staged.md) — in .triages only notes/ (+ upstream-watch.md) are tracked; never git add docs_*, tickets, resources
- [Tickets: a folder each](conventions/tickets-one-folder-each.md) — .triages/tickets/<slug>/ with README.md + repro files; URL in the status line once filed
- [Commit subject format](conventions/commit-subject-format.md) — `type(scope): lowercase desc` like PR titles; commit-msg hook reads pr_title.yaml's types
- [Workflow steps call scripts](conventions/workflow-steps-call-scripts.md) — a run: step is one command; loops, branches, sourced libs go in .github/scripts

## Build, test, verify
- [Build workflow](build/build-workflow.md) — release build; probe loop; targeted suite for targeted changes; rebuild first, count failed/, wipe after kills
- [README test badges](build/readme-test-badges-after-suite.md) — after a non-regressing full suite: total, passed, %
- [IR diff verification](build/spp-ir-diff-verification.md) — diff out/llvm/**/*.ll, normalise Uids, print count
- [Mangled names may change](build/mangled-names-may-change.md) — refactors may rename; check defines stay one-to-one
- [Compiler probe harness](build/spp-probe-harness.md) — scratch fixture for one-file probes; pipes hide segfaults
- [gtest-parallel crash reporting](build/gtest-parallel-crash-reporting.md) — segfaults say "killed by signal"
- [SHOULD_FAIL checks the error type](build/should-fail-checks-error-type.md) — catches only the named error (or a subtype); another error fails the test with "a different error"
- [Test suite stage scope](build/spp-test-suite-stage-scope.md) — suite runs codegen + verify; LLVM context per compile (N1.12); identities cleared per compile (N1.13)
- [Test harness std refresh](build/spp-test-harness-stale-std.md) — SppBootstrap.Fixture pulls once per run; run spp_tests from <build>/tests or it uses ~/tests/test_outputs
- [Intrinsic removal order](build/std-intrinsic-removal-order.md) — keep a removed intrinsic registered until SPP-STL stops declaring it; else every gtest compile ICEs
- [Codegen checks suite](build/codegen-checks-suite.md) — tests/codegen/run.sh, ~6 min with check-intrinsics (KNOWN list in intrinsics.py); new checks on lib.sh
- [Generated ownership tests](build/generated-ownership-tests.md) — check-ownership.sh: shapes x parts x early exits, each value dropped once; new owning asts get a `shape_*`
- [Generated value-in-type tests](build/generated-value-type-tests.md) — check-value-types.sh: each way to write a comp value x place x use does what the literal does; open bugs in KNOWN
- [Generated ABI layout tests](build/generated-abi-layout-tests.md) — check-abi-layouts.sh: conventions x fields x kinds x uses; a new convention needs a rule in laid_out
- [Test group bugs](build/spp-test-group-filter-bugs.md) — novel !test group segfaults; --group filter misbehaves
- [s++ test writing idioms](build/spp-test-writing-idioms.md) — destructure-only patterns, literal-only unary minus; benchmark idioms (Arr type, closures, black_box, formatted println)
- [Syntax rewrites from a parser dump](build/syntax-rewrites-from-a-parser-dump.md) — temp registry + dtor erase, gtest dumps byte offsets; snippets in raw strings, heredocs, sh quotes
- [Printers are round-trip tested](build/printers-are-round-trip-tested.md) — ToString must parse back with the same tokens; snippets in test_parse.cpp and the std check it
- [Parser error differential](build/parser-error-differential.md) — gtests check only that a syntax error throws; diff two binaries' errors over mutated gtest snippets
- [Stale module objects](build/cmake-stale-module-objects.md) — a changed .cpp may not rebuild; touch it; a deleted .ixx needs a reconfigure; ninja dyndep assertion fix
- [Split macro headers](build/split-macro-headers.md) — macros.hpp edit = 11 min rebuild; use narrow headers
- [Genex on one line](build/cmake-genex-no-line-breaks.md) — a wrapped generator expression splits into args; ninja "bad $-escape"; use a variable
- [Local fuzz build](build/fuzz-build-local.md) — SPP_FUZZ tree = coverage tree flags + -DSPP_FUZZ=ON; tests/fuzz/run.sh; no ulimit -v; targets.cpp + regressions/ replayed by SppFuzzRegressions
- [Windows local setup](build/windows-local-setup.md) — .tools/setup-windows.sh runs CI's MSVC-lane setup locally; LF clone, Native Tools prompt
- [Enable debugging](build/enable-debugging-script.md) — .tools/enable-debugging.sh: perf + gdb -p permissions (sysctl, until WSL restarts); --off restores
- [ASAN for LLVM crashes](build/asan-build-for-llvm-crashes.md) — gdb can't unwind LLVM; -DSPP_SANITIZER=address
- [heaptrack needs mimalloc removed](build/heaptrack-needs-mimalloc-removed.md) — -DSPP_NO_MIMALLOC build + patchelf out libmimalloc
- [Stderr behind progress bar](build/spp-stderr-behind-progress-bar.md) — tr '\r' '\n' before grepping
- [Binary memory cap](build/spp-run-binary-memory-cap.md) — ulimit -v guard in cli.cpp, default 90% of RAM; keep it
- [Every codegen part has a benchmark](build/every-codegen-part-has-a-benchmark.md) — new AST with codegen or codegen module: a `covers` entry or exempt.txt reason; pre-commit checks
- [long-function instructions vary](build/compile-bench-long-function-instructions-vary.md) — cachegrind count swings 5-9% per run (LLVM trimLocationRanges); judge by counters or cg_diff
- [std tests can't see unreachable](build/std-tests-cannot-see-unreachable.md) — spp test defaults to rel+LTO (`-m dev` keeps it); virtual base, no prior call
- [Local review before push](build/local-review-before-push.md) — pr-review-local skill: CI's review prompt on the local diff; run before a branch's first push

## Areas (open the area's INDEX.md when the work touches it)
- [Toolchain](toolchain/INDEX.md) — GCC/clang C++20 module bugs and workarounds, LLVM wrapper module, linters (23)
- [CI and platforms](ci/INDEX.md) — workflow quirks, compiler caches, macOS libc++, MSVC bugs, cross-target blockers (56)
- [Type identity](types/INDEX.md) — TypeKey/stamps, aliases, variant order, TypeEq vs Assignable, Self, comp key folding (18)
- [Generics](generics/INDEX.md) — inference, variadic packs, sups and attach, overload resolution (42)
- [Analysis internals](analysis/INDEX.md) — scopes and the walk API, stages, cloning, errors, perf (55)
- [Language semantics](language/INDEX.md) — affine ownership, drops, borrows, case/patterns, closures, generators (45)
- [Codegen and runtime](codegen/INDEX.md) — coercion, layout, mangling, hardening keys, abort path, source lines (52)
- [Std and sibling repos](repos/INDEX.md) — SPP-STL and sppc: what lives where, prelude, link-time library checks (8)

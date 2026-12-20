---
name: ir-value-names
description: Name every Name-taking LLVM call with a plain literal (no uid) bar void results; discarded unless --emit-ir
updated: 2026-12-20
---

Every LLVM API call that accepts a name (`IRBuilder::Create*`'s `const Twine &Name`, `BasicBlock::Create`,
`Function::Create`, `PHINode::Create`, `GlobalVariable`, the `CreateConst*GEP*` family) is given one: in codegen and in
our own passes (`llvm_passes/`). The style is a lowercase dotted literal, `"area.part.detail"`, with no `Uid()` (since
2026-12-13): LLVM makes a clashing local name unique within its function (`case.end`, `case.end1`), and no uid reached a
global, function or type name. A suffix that carries meaning stays: an element or capture index, a runtime step's name,
a global's name. `Uid()` is kept for S++ symbols only (`$_iter`, `$gen_with`, `$closure`, hidden packs, generated
bindings), which live in our own scopes.

Exceptions: **a void-typed result must not be named.** `Value::setName` asserts "Cannot assign a name to void values!"
in an assertions build of LLVM, so a call to a void function or intrinsic (`free`, drop fns, `coro.resume`/`destroy`,
`trap`, `debugtrap`, `prefetch`, `sppc_check_failed`, `sppc_set_args`) and a forwarding thunk of a void callee get no
name. A pass that replaces a value moves the old name across with `takeName` instead of making one up
(`llvm_pass_large_aggregates.cpp` does).

Two traps. `CreateIntrinsic(ID, {}, {})` is ambiguous to GCC (types+args, or args+FMF source); write
`CreateIntrinsic(ID, {})` for a no-argument intrinsic, not a trailing `""`. And LLVM appends its uniquing digits to a
local name with no separator (globals get `.N`), so a name ending in a digit reads as another: with uids,
`case.pattern.value.$8242` became `…$824242` (uid + counter 42). A file that stops calling `Uid()` must also switch
`IMPORT_UTILS_AND_UID` to `IMPORT_UTILS` once its `import spp.utils.uid;` goes (the macro names `spp::utils::Uid`). A
`tests/codegen` check matching names must allow both spellings: LLVM quotes a name only when it has a character it
cannot print bare, so `%"case.pattern.is$12"` became `%case.pattern.is` without the uid, and a check grepping the
quoted form failed quietly (`check-case-patterns.sh`, found 2026-12-20; match `%"?case\.pattern\.is`).

**Why:** the maintainer chose "all names, not none" (2026-12-12) after finding the use mixed: about 400 calls named,
about 64 nameable ones not; all were named on 2026-12-13, leaving only void results and `takeName` sites unnamed.
Unnamed values print as `%17`, which breaks the readability of `--emit-ir` output and of the `tests/codegen` checks that
match on names. **Local names are discarded unless `--emit-ir`** (2026-12-13): `CompilerBoot` sets
`setDiscardValueNames(not EmitIr)` on the compile's context, so a normal build pays nothing for them, and globals keep
their names either way. Proved neutral: with and without, `spp.o` and the binary are byte-identical (dev and rel). That
relies on nothing in spp reading a local value's or block's name back; keep it so. A verifier error or LLVM crash dump
without `--emit-ir` shows `%17`: re-run with it.

**How to apply:** pass a name to every new nameable call; leave it out only for a void result, and never pass `""`
(write nothing instead). A helper that makes IR takes its name as `llvm::Twine const &` and forwards it (2026-12-13;
`Twine` is exported from `headers/wrappers/llvm.ixx`), so a helper's own suffixes (`name + ".elem"`) build no string; a
literal costs nothing until LLVM stores it. Never store a Twine or bind one to `auto`: it points at its parts, which die
at the end of the full expression; end it in `.str()` to keep it. Exception: a name for an API taking `StringRef` (a
struct type's, `StructType::create`) stays `StrView`. A comment once blamed a non-deterministic miscompile on a value
name repeated across pattern levels (`NarrowedPayloadPtr`); dropping uids repeats such names freely and left every
instruction the same (2026-12-13), so it was most likely the heap corruption of that time
(`build/spp-ir-diff-verification`), not names. To list the gaps, a scanner that parses each call and checks the Name
argument was written for the audit (scratchpad `twine_scan.py`, not kept).

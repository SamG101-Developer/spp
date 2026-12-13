---
name: ir-value-names
description: Every LLVM call that takes a Name gets one ("area.part" + uid), except void results; 2026-12-12 audit found ~64 gaps
updated: 2026-12-12
---

Every LLVM API call that accepts a name (`IRBuilder::Create*`'s `const Twine &Name`, `BasicBlock::Create`,
`Function::Create`, `PHINode::Create`, `GlobalVariable`, the `CreateConst*GEP*` family) is given one: in codegen and in
our own passes (`llvm_passes/`). The style is lowercase dotted `"area.part.detail"`, plus `uid` (`"." + Uid()`, a
`$N` counter) when one value per AST node is made, so that a construct's blocks and values share a suffix.

Exceptions: **a void-typed result must not be named.** `Value::setName` asserts "Cannot assign a name to void values!"
in an assertions build of LLVM, so a call to a void function or intrinsic (`free`, drop fns, `coro.resume`/`destroy`,
`trap`, `debugtrap`, `prefetch`, `sppc_check_failed`, `sppc_set_args`) and a forwarding thunk of a void callee get no
name. A pass that replaces a value moves the old name across with `takeName` instead of making one up
(`llvm_pass_large_aggregates.cpp` does).

**Why:** the maintainer chose "all names, not none" (2026-12-12) after finding the use mixed: about 400 calls named,
about 64 nameable ones not (the f8 rounding in `llvm_fn_impls.cpp`, `llvm_coerce.cpp`'s array/struct copies, the
closure env helpers in `llvm_fn.cpp`, `llvm_pass_air.cpp`, a few in asts). Unnamed values print as `%17`, which breaks
the readability of `--emit-ir` output and of the `tests/codegen` checks that match on names. Names cost nothing in
the object file: nothing in spp reads a local value's or block's name back. The context does not discard names
(`setDiscardValueNames` is never called).

**How to apply:** pass a name to every new nameable call; leave it out only for a void result, and never pass `""`
(write nothing instead). A helper that makes IR takes a name parameter and forwards it. Today such helpers take
`Str const &`, `StrView` or `char const *` and `llvm::Twine` is not exported from `headers/wrappers/llvm.ixx` (only its
`operator+`); which of these to standardise on was still open on 2026-12-12. To list the gaps, a scanner that
parses each call and checks the Name argument was written for the audit (scratchpad `twine_scan.py`, not kept).

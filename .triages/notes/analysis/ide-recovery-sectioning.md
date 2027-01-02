---
name: ide-recovery-sectioning
description: "How the IDE (--message-format=json) error recovery works: per-member sectioning from analysis on, overrides checked on the way to E45, E45 suppression for failed blocks, and what stays unrecoverable"
updated: 2026-12-30
---

Recovery only runs with the diagnostic sink on (`CompileReportingJson`, i.e. the IDEA plugin). Normal compiles still stop at the first error. State as of 2026-10-04:

- **Unit = module member** (a whole `sup` block, not one method). `CheckMember` in
  `module_implementation_ast.cpp` catch, `diagnostic_sink::Report` (poisons the member by AST pointer), and later stages
  skip poisoned members. Analysis and the memory check are sectioned (a member's signature is part of its analysis since M.8e.1); pre-processing and `DeclareNames` are NOT, but for `sup` headers - an error
  there still drops the whole index.
- **A `sup` block recovers on its own** (M.8e.3b): `diagnostic_sink::Recover` around its header (`QueryHeaders`, `QueryHeaderApart`),
  each match (`MatchBlockOrWait`) and a type's clashes (`SettleMemberClashes`). A type keeps its other blocks. A block whose header
  failed (`sup_blocks::HasFailed`) is not matched, so a use of its members is E26 beside the real error.
- **A bad override (E62, E63) is reported, not the abstract type use (E45) it causes**: a block's members are checked in
  its analysis, or earlier by what is about to raise E45 (`type_members::QueryOverrides`, from
  `common_errors::RequireNotAbstractByValue`; `SupPrototypeExtensionAst::QueryMembers`). There the error is caught and
  reported against the *block*, not the member that asked, or it would be reported twice and the suppression below
  would miss it. Until M.8c.3 a separate pass did this, which was too late for a value in a `sup` header.
- **Scopes need no recovery**: a failed member leaves the scope manager where it was, as its scope guards unwind
  ([[scopes-recorded-on-asts]]), and the next member enters its own scopes.
- **Index-only analysis must never raise**: `TypeStatementAst::_IndexWrittenTarget` analyses the
  written `type`/`use` target (only while indexing) inside try/catch. A bare generic (`use std::option::Opt`) throws and gets no record.
- **E45 suppression**: `type_members::HasBadOverride` - no abstract type use is reported of a type with an extension block
  whose member check failed (`HasBadMembers`), misnamed or with another signature. Instance sup scopes share the template
  block's AST (`MakeSupInstance` copies the scope, not the AST), so it works for generics. The abstract check in
  `overload_resolution.cpp` was NOT given this treatment.

**Why:** a stale std (`spp-stl` with the `RawBuf` `or None` returns) gave the plugin one misleading E45 and an empty
index; now it gets both real E62s, the unrelated E94s, and a full index.

**How to apply:** tests live in `tests/compiler/test_msc_json_diagnostics.cpp` (`RecoveringCompile` fixture). Any new
stage-level recovery needs a crash probe in JSON mode, not just a pass. Related: [[sup-attach-fixed-point]],
[[spp-meta-flags-are-per-stage]].

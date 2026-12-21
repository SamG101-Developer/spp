---
name: use-statement-annotations-and-privacy
description: "A use moves its annotations onto its generated type/cmp but stays their _Ctx; only !cfg is allowed; imports are module-private, checked at once"
updated: 2026-12-19
---

A `use` is converted in stage 2 into a generated `TypeStatementAst` (`use_statement_ast.cpp`) or, for a value,
`CmpStatementAst` (`use_statement_variable_ast.cpp`), and its annotations are moved onto it. They keep the `use` as
their `_Ctx` (set in the use's stage 1; the conversion's stage 1 never runs), so `_CheckTarget`'s rules, which test
for a `TypeStatementAst`/`CmpStatementAst` context, never matched them: any annotation was accepted silently, and
`_ApplyVisibility` did nothing (a `use` is no `VisibilityAst`). `AnnotationAst::Stage7_AnalyseSemantics` now raises
E141 for any annotation but `!cfg` on a `use`; the prelude's `!cfg(...) use std::number::F128` needs `!cfg`.

What a `use` brings in is private to its module whatever its annotations: `IsModuleMemberVisibleImpl` returns
same-module for `IsImport()` symbols, and `RaiseIfNotVisible` raises E140 naming the defining path. Because that does
not wait for stage 5 annotations, `TypeIdentifierAst::_CheckAccess` checks an import at once (other visibility is
queued for `CheckPendingVisibility` after stage 5), and `UseStatementVariableAst::Stage3_GenTopLvlAliases` checks an
imported value target. Before, a generic class re-exported through another module's `use` failed with E72 in stage 4
(`aliases::StatementTarget` attaches no parameters to a use-of-use ending at a class), hiding the access error.

**Why:** the design is that `use` never re-exports; the symbol is imported from its defining module.

**How to apply:** a new AST that converts to another and moves its annotations must check them against itself, not
the conversion. Multi-module cases can't be gtests (the harness is one `main.spp`, where `main::` names the function);
test through a `use` inside a std module (`std::vector::RawBuf`, `Formatter`, `cold`).

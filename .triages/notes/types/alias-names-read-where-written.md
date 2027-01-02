---
name: alias-names-read-where-written
description: "Alias targets must be read/stamped in DeclScope (or the last alias that supplied the names), never the target class's LinkedScope; KeyAliasTarget reads a generic sup block's alias through the reader's bindings"
updated: 2026-12-30
---

**Checked 2026-12-30:** an alias is read and linked on demand ([[alias-params-read-on-demand]]); `RecursiveAliasSearch`,
`_TargetWrittenScope`, `DeclScope`, `BoundAlias` and `FollowBoundAlias` are gone. The rule still holds, but the mechanisms
below are history up to "How to apply"; the last section, on `KeyAliasTarget`, is current.

An alias's `LinkedScope` is its target class's own scope, where that class's parameters shadow names: `type Mine = Vec[A]` in `sup A`, read in `Vec`, is `Vec[A=A]`. So:
- `AliasTarget` and `KeyIn` read `DeclScope` first.
- `TypeStatementAst::Stage4` stamps in `_TargetWrittenScope`, from `RecursiveAliasSearch`'s 4th result. That is the last alias whose own `Written` supplied the names; a `use` alias that only carries the arguments on does not move it.

A binding to an alias whose target was not made yet (an instantiation during the alias stage) records `TypeSymbol::BoundAlias`. `FollowBoundAlias` re-links it on read, in `AsBoundSymbol` and in `FindParamBinding`, using pure lookups only. Without it, `type MyString = Str` gave `RawBuf[U8]` `T=SizedInteger` (the template) and codegen segfaulted.

**How to apply:** when an alias resolves "wrongly" only in some context, check which scope its written names are read in. Related: [[use-imports-are-alias-symbols]].

**An alias in a generic `sup` block is read through the reader's bindings (2026-12-28).** `type In = Bx[Q]` records its target
as `Bx[Q]`, and a function's instance finds the template block's alias, so `KeyAliasTarget` reads the target through the
scope asking (`Q` is `U32` there). It does not when `WrittenIn` binds those parameters itself: that is a `MakeSupInstance`
copy, read already, and `Q = Opt[Q]` would be applied twice. The target's instance may not exist yet, as nothing else need
name `Bx[U32]`; `TypeRef::FromId` makes it when the identity is closed.

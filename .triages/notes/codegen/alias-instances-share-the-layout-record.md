---
name: alias-instances-share-the-layout-record
description: "An alias's TypeSymbol shares its target's LlvmInfo; codegen reads a layout through LayoutOf or GetLlvmTypeOf, never the record"
updated: 2026-12-30
---

An alias has no layout of its own. Its symbol holds its target's `LlvmInfo`, set by `TypeSymbol::LinkTo`. An instance of a
generic alias has no symbol of its own since 2026-12-28: `monomorphization::FindOrMakeClsInstance` files its target's
instance under the alias's identity, so there is one symbol and one record for both.

**Why:** until 2026-12-30 about 15 places read `LlvmInfo` directly, right only if something had filled it in. When alias
instances stopped being filed on their target class's list (H.1a), nothing filled theirs, and almost every program
stopped on a null LLVM type. A field index was quieter: an empty field map means declaration order, so an unfilled
record is a wrong field: `drop(p)` of a `Pair[S32, Vec[S32]]` once dropped the `S32` as the `Vec`, as the bound `T` had a
copy of the LLVM type without its field order (2026-09-05). `check-ownership` covers that path now; to check one by
hand, compare the struct's `= type { .. }` line with the `getelementptr`'s index ([[spp-ir-diff-verification]]).

**How to apply:** codegen gets a type through `GetLlvmTypeOf`, and a type with its field positions through `LayoutOf`
(`EmitPartPtr` does), which lays it out if needed and is an internal error for one with no layout. Only `llvm_type`,
`llvm_abi` and `FillLlvmLayout` touch `TypeSymbol::LlvmInfo`. A stand-in ("Self", a bound `T`) has an empty record of its
own: `LayoutHolderOf` finds the symbol that has the layout, and nothing is copied.

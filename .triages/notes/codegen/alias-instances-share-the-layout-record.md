---
name: alias-instances-share-the-layout-record
description: "An alias's TypeSymbol shares its target's LlvmInfo; some codegen reads LlvmInfo->LlvmType directly, so a record nothing filled is an ICE or a wrong field"
updated: 2026-12-28
---

An alias has no layout of its own. Its symbol holds its target's `LlvmInfo`, set by `TypeSymbol::LinkTo`. An instance of a
generic alias has no symbol of its own since 2026-12-28: `monomorphization::FindOrMakeClsInstance` files its target's
instance under the alias's identity, so there is one symbol and one record for both.

**Why:** `GetLlvmTypeOf` lays a type out when asked, but `llvm_variant`, `llvm_coerce` and `llvm_drop` read
`LlvmInfo->LlvmType` directly, which is right only if something filled it in. When alias instances stopped being filed on
their target class's list (H.1a), nothing filled theirs, and almost every program stopped on
`Assertion failed: llvm_subject_ty != nullptr` in `NarrowedPayloadPtr`. `GetPhysicalFieldIndex` is quieter: it takes an
empty field map as declaration order.

**How to apply:** a new way to make a type symbol that stands for another shares that one's `LlvmInfo`. In codegen, get
the type through `GetLlvmTypeOf`, which also fills the record.

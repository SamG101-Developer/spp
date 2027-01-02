---
name: extends-annotation-desugar
description: "`!extends[M, ...]()` on a class is a pre-processing desugar to unconditional empty `sup [params] Cls[params] ext M { }` blocks; every check is the block's"
updated: 2027-01-01
---

`!extends[Copy, Marker]()` on a class (implemented 2026-12-19, modelled on Rust's `#[derive]`) stands for one empty
`sup [params] Cls[params] ext M { }` block per type argument. `ClassPrototypeAst::PreProcess` builds each
(`MakeExtendsSup`) and inserts it after the class in the module's members, so `DeclareNames` and on see an ordinary block:

- **Found by how it is written**, as `!cfg` is, since no name resolves in pre-processing: `cfg::ApplyCfg` (`MarkEarlyBuiltin`) sets
  `Builtin` for `std::annotations::extends`, or the bare name unless the module declares a function of it. Any other path
  is another annotation (#163). A prelude line must name `std::annotations::cfg` in full, as each module has a copy (#164).
  The annotation stays on the class and resolves to `std::annotations::extends[..Ts]` in analysis (`kExtends`), which
  rejects non-type arguments (E51/E73) and non-class targets (E81). The desugar skips comp and keyword arguments.
- **Unconditional.** Parameters come from `GnParamGroup->OptionalToRequired()`: the class's own constraints stay,
  defaults go. Conditional markers (`sup [T: Copy] Arr[T, n] ext Copy`) stay hand-written; that is a convention.
- **Every check is the block's**: copyable attributes (E78), E60 against a written block or a repeated type, E26
  for an unknown type. The block's tokens and `Cls[params]` sit at the argument's position, so errors point at it;
  `Cls[params]` is not source-written, so the LSP index does not record it there.
- **`()` is required**: the grammar takes generic arguments only in the call form (`ParseAnnotationCall`).

**Why:** std had ~20 empty marker blocks (15 `Copy`); user code needs one for every small error or tag type.

**How to apply:** the prelude imports `std::annotations::extends`, so a std without it fails every compile: std must
ship with the compiler (gtests clone pushed std). Tests: `AnnotationAst_BuiltinExtends` in
`tests/compiler/test_ast_annotation_ast.cpp`. Related: [[zero-type-implies-copy]], [[markers-only-from-own-package]],
[[e60-double-extension-order-dependent]].

---
name: special-lowering-needs-matching-layout
description: Lowering, layout and debug info each switch over codegen::ShapeOf (one TypeShape per type); drift before it made Ptr[T], int24 and Generated mismeasure
updated: 2027-01-01
---

`size_of` (and every `RawBuf` decision built on it) comes from `codegen::LayoutOf` (llvm_size.cpp), not from the LLVM
type. `LayoutOf` walks a class's attributes unless it special-cases the type. So a type that `RegisterLlvmTypeInfo`
(llvm_type.cpp) lowers to something other than a struct of its fields has to be special-cased in `LayoutOf` too, or
it measures as its fields.

`b062ec24` (2026-11-11) lowered the field-less `Ptr[T]` to a bare pointer next to `NonNull`, but `LayoutOf` still
special-cased only `NonNull`. So `size_of[Ptr[T]]` was 0, and so was any class holding a `CVoidPtr`.
`RawBuf::is_storage_free` (`size_of[T]() * cap == 0`) then took such a class as zero-sized: `Vec` never allocated
for it, and `append` stored the 8-byte value through the empty buffer's dangling `0x1`. That was every shield test that
built a `LibCtx` (`Vec[Handle[ProviderKind]]`), as `SIGSEGV at address 0x1`. Fixed by
`type_predicates::IsTypePointer`, used by all three of lowering, debug info and layout.

Again 2026-12-04: `LayoutOf` listed the named number types (`S8`...`S256`, `F16`...`F128`) while lowering and debug
info read the width `w` of any `SizedInteger`/`SizedFloat`, so `size_of[SizedIntegerSigned[24_u32]]` (an `i24`, 4
bytes) was 0. `LayoutOf` now matches the templates and reads `w` as lowering does.

Again 2026-12-05: lowering makes the field-less `Generated[Yield]` a `{ptr, ptr}` pair, but `LayoutOf` had no case for
it, so `size_of[Generated[S32]]` was 0, not 16. Fixed beside the other fat pointers.

Since 2026-12-05 (codegen-simplify 3.1) the three chains are one classification: `codegen::ShapeOf(ref, scope)`
(llvm_size) gives a `TypeShape` (`Unlaid`, `Void`, `Bool`, `Int`, `F8`, `Float`, `Ptr`, `DynPtr`, `FnPair`,
`Generated`, `Handle`, `Array`, `Tuple`, `Variant`, `Struct`), and `RegisterLlvmTypeInfo`, `LayoutOf` and
`DebugTypeOf` each `switch` over it with no `default`. The variant tag width and payload cap are `kVariantTagBits` and
`kMaxVariantPayloadAlign`, both exported from llvm_size.

Again 2027-01-01, for plain classes: `LayoutOf` always sorted the fields the S++ way and left out the pointers of a
superimposed `Gen`/`Fun*`, so an `!ffi` `{U8, U64, U8}` measured 16, not 24, and a `Vec` of four wrote past its buffer.
Both now go by `Abi::FieldOrder`, and `FillLlvmLayout` stops with an internal error, naming the type and both sizes, if
`SizeOf` is not the size of the struct it just filled. That also found a tuple's borrowed element lowered as the value
borrowed, not a pointer (types only: E2 refuses such a tuple as a value). `tests/codegen/check-type-sizes.sh`.

**Why:** lowering, debug info and layout each decide a type's shape. A rule written out in each drifts, and only
layout's copy is invisible: for anything but a class or tuple, a wrong size is no build error, only wrong allocation.

**How to apply:** a type with a special lowering gets its own `TypeShape` and a line in `ShapeOf`; the compiler then
asks for a case in each of the three switches. Check a new lowering with `tests/codegen/check-pointer-layout.sh`-style run tests, not only IR. A gtest
compiles and verifies but never runs the program. Related: [[opaque-struct-layout-cache]].

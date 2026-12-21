---
name: gcc-verify-unstripped-args-ice
description: "GCC ICE 'in verify_unstripped_args_1, at cp/pt.cc': a TEMPLATE_SYMBOLS lambda lifted to a static fn; an inline static Set member in an .ixx; a new struct or Vec<Str> const& param in llvm_mangle.cpp"
updated: 2026-12-21
---

GCC 16 (`/usr/local/gcc-dev`) stops `type_key.cpp` with `internal compiler error: in verify_unstripped_args_1, at
cp/pt.cc:1283`, pointing at `std::vector`'s move assignment (`stl_vector.h:875`), when the `symbol_of` lambda in
`scopes::WithoutVoidFnArgs` (a lookup in `common_types_precompiled::TEMPLATE_SYMBOLS`) is lifted into a file-level
`static` function and called from it, whether that helper takes a `Shared<TypeAst> const&` or a raw pointer. Leaving the
lambda where it is and doing the same lookup in a separate small static function (`IsTupTemplate`) compiles. Seen
2026-12-01 (item 24 of the feature-freeze bug hunt); the restored files built at once, so it was not stale module state.

A second trigger, 2026-12-02 (GCC 17 dev): an `inline static Set<analyse::scopes::TypeId>` data member of the
exported `TypeIdentifierAst` in `type_identifier_ast.ixx`, reported at `ankerl/unordered_dense.h:3981`. The same set
as a file-level `static` in the `.cpp` compiles (`TypeArgsChecked`; only the implementation used it).

A third, 2026-12-21 (GCC 17 dev), in `codegen/llvm_mangle.cpp`: reported at `stl_iterator.h:1027` from the
unchanged genex pipeline over `HeaderOf(id).PackElements` in `ManglePackTypeId` (a plain loop over the same vector
then stopped too, so the reported line is only where the poisoned instantiation is first used). Two separate edits each
set it off: a new file-local struct of two `TypeAst const*` (in `namespace {}` or not), and a static helper taking
`Vec<Str> const&`. A `Pair<...>` return and a `Span<Str const>` parameter compile. Found by adding the edits to the
original file one at a time and compiling the one object (`ninja -t commands <obj>`, the last line run by hand).

**Why:** a GCC template-instantiation bug, not the code; it costs a long rebuild to find each time.
**How to apply:** keep `Set`/`Map` statics out of module interfaces (a file-level static in the `.cpp`). On this ICE
in a file just edited, back the edit out (`git diff` to a patch, `git checkout` the
file) to confirm it is the edit, then reshape it (keep the lambda, add a separate helper) rather than chase GCC.
Related: [[gcc-modules-vtable-key-function]].

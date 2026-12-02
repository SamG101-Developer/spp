---
name: gcc-verify-unstripped-args-ice
description: "GCC ICE 'in verify_unstripped_args_1, at cp/pt.cc': a TEMPLATE_SYMBOLS lambda lifted to a static fn; an inline static Set member in an .ixx"
updated: 2026-12-02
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

**Why:** a GCC template-instantiation bug, not the code; it costs a long rebuild to find each time.
**How to apply:** keep `Set`/`Map` statics out of module interfaces (a file-level static in the `.cpp`). On this ICE
in a file just edited, back the edit out (`git diff` to a patch, `git checkout` the
file) to confirm it is the edit, then reshape it (keep the lambda, add a separate helper) rather than chase GCC.
Related: [[gcc-modules-vtable-key-function]].

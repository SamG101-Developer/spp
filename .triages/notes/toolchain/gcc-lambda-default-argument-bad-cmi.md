---
name: gcc-lambda-default-argument-bad-cmi
description: "A lambda as a default argument in an .ixx member (FuncRef<void()> f = [] {}): GCC writes a CMI it can't read back, 'Bad file data'"
updated: 2026-12-12
---

GCC 16 compiles an `.ixx` whose member declaration has a lambda default argument, e.g.
`auto _SkipSizeScope(ScopeManager *sm, FuncRef<void()> in_scope = [] {}) const -> void;`, but every importer then
fails with `error: failed to read compiled module cluster N: Bad file data` and `fatal error: failed to load binding
'spp::asts::X@spp.asts.x'` (2026-12-12, `array_literal_repeated_element_ast.ixx`). Dropping the default and passing
`[] {}` at the call sites fixed it.

**Why:** GCC's module streaming mishandles the closure type of a lambda in a default argument.

**How to apply:** no lambda default arguments in module interfaces: pass the no-op at each call site (or add an
overload defined in the `.cpp`). `FuncRef` is `std::function_ref`, which has no null state, so `= nullptr` is not an
option either. The error names the importing TUs, not the `.ixx`, so look for a recent default argument there.

---
name: references-and-opt-refs-not-pointers
description: "Params: T & / T const & by default, Opt<T&> / Opt<T const&> when absent is allowed; raw pointers only for LLVM types"
updated: 2026-12-18
---

A parameter that borrows an object (no ownership transfer, no copy or move) is spelled by whether it may be absent:

- **Never absent:** `T &` or `T const &`. This is the default: `ScopeManager`, `CompilerMetaData`, `LlvmCtx`, scopes,
  symbols, ASTs.
- **May be absent:** `Opt<T&>` or `Opt<T const&>`, defaulting to `= Nullopt` where a default makes sense. Never a
  `T *` that may be `nullptr`.
- **Raw pointers only for LLVM types** (`llvm::Value *`, `llvm::Type *`, `llvm::Function *`, ...), which is LLVM's own
  idiom and how its API hands them over, and for C interop (`char const *`, `void *`).
- Ownership still moves through `Unique`, `Shared` or by value, as before.

**Why:** the maintainer's decision on 2026-12-18. A pointer says "maybe null" but rarely means it: a survey that day
found `ScopeManager *` in about 1,240 parameters with one null check, `CompilerMetaData *` in about 1,290 with a
handful, and `LlvmCtx *` in about 570 with one, while the same types were also taken by reference elsewhere (about 315,
117 and 47 times). `Opt<T&>` says absence in the type, and the reader has to check it before using the value.

**How to apply:**

- `Opt` is `beman::optional::optional` on every lane until MSVC's STL has `std::optional<T&>` (see
  `.triages/upstream-watch.md` U32). `Opt<T&>` follows C++26: assignment rebinds, it never assigns through.
- A plain lvalue converts implicitly (`f(x)` for `f(Opt<S const&>)`), as does `Opt<S&>` to `Opt<S const&>`. A pointer
  that may be null goes in through `FromPtr(p)`; one that cannot be null as `*p` (`*this`, not `FromPtr(this)`).
  `ToPtr(o)` gives the address back, or `nullptr`, where a pointer is still needed (a pointer member, a set of
  pointers, an API not yet migrated). Both are in `utils/types.ixx`.
- **`==` and `!=` on an `Opt<T&>` compare the objects, not their addresses**: `a == b` for two of them, or `o == p`
  against a value, calls `T`'s `operator==`. Where identity is meant, write `ToPtr(a) == ToPtr(b)`. The build only
  catches this when `T` has no `operator==`; with one, the meaning silently changes.
- Unlike `T const &`, `Opt<T const&>` refuses a temporary (its constructor from a prvalue is deleted), so a caller
  passing `Make()` has to name a local first.
- At a library boundary, `FromStd` / `ToStd` (`utils/types.ixx`) convert values between `Opt` and `std::optional`.
  `Nullopt` converts to either, so pass it straight to LLVM's `std::optional` parameters.
- Migration done 2026-12-18: nullable pointers to `Opt<T&>`; `sm`, `meta`, `ctx` to references (stage virtuals and
  `SPP_LLVM_FUNC_INFO` included); then the AST, scope and symbol pointers. A pre-commit check is planned.
- Pointer parameters left on purpose: the symbol constructors (they store nullable `Scope*`/AST pointers),
  `T*` templates (`AstClone`, `CloneAs`, `AstAs`, `FromPtr`), the symbol table's `I*`/`S*` keys, `TypeId`/`CompId`
  (interned handles), lambdas over `Vec<T*>` ranges, and `ParkCompile` (takes ownership; wants a `Unique`).
- A parameter only passed on into an `Opt` sink may be null even with no check of its own: `NewManagerAt` (none
  restarts at the global scope), `FormatterOf`, `MangleTypeId`'s `naming`, `CallArgsId`'s scope. Trace a pointer's
  callers before making it a reference, not just its body.
- Members that store one of them (`ctx->Sm`, `_OwnerCtx`, `MetaGuard::_Meta`, lowered-call `.Sm`/`.Meta`) stay
  pointers, set with `&x`. A lambda that holds `sm` or `meta` must capture `&sm`, `&meta`: by copy is now an object
  copy, not a pointer copy.

Related: [[dead-code-sweep-skip-types]] (types.ixx holds aliases), [[symmetry-levels-up]].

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
- A plain lvalue converts implicitly (`f(x)` for `f(Opt<S const&>)`), as does `Opt<S&>` to `Opt<S const&>`. From a
  pointer that may be null, write `p ? Opt<S const&>(*p) : Nullopt`.
- Unlike `T const &`, `Opt<T const&>` refuses a temporary (its constructor from a prvalue is deleted), so a caller
  passing `Make()` has to name a local first.
- At a library boundary, `FromStd` / `ToStd` (`utils/types.ixx`) convert values between `Opt` and `std::optional`.
  `Nullopt` converts to either, so pass it straight to LLVM's `std::optional` parameters.
- Existing pointer parameters are legacy, being migrated in this order: nullable pointers to `Opt<T&>` first, then
  `sm`, `meta` and `ctx` (including the AST stage virtuals) to references, then the remaining AST and symbol pointers.
  Write new code to this rule now. A pre-commit check is planned once the migration is done.

Related: [[dead-code-sweep-skip-types]] (types.ixx holds aliases), [[symmetry-levels-up]].

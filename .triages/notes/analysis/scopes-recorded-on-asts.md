---
name: scopes-recorded-on-asts
description: "Each ast records the scope it opens; stages enter it by ast (ScopeManager::Open/Enter, one guard). There is no scope walk any more: nothing to keep in step, nothing to skip"
updated: 2026-12-24
---

`Ast::GetAstScope()` is **the scope that ast opened**, null for one that opens none. It is not where the ast was
declared. `ScopeManager` only says where an analysis stands (`CurrentScope`):

- `sm.Open(name, ast)` adds a scope inside the current one, records it on `ast` and stands in it. The stage that
  creates scopes calls it: `DeclareNames` for declarations, analysis for bodies.
- `sm.Enter(ast)` stands in the scope `ast` recorded. Every other stage calls it.
- Both return a `ScopeGuard`. It hides the scope's `let` bindings on entry; at the end of its block, or as an error
  unwinds, it reveals them and puts the manager back where it was ([[spp-same-scope-shadowing]]).
- `NewManagerAt(scope)` stands somewhere to read, without entering (bindings stay revealed). `AddScope` makes a scope no
  one ast opens (a namespace).

A stage with nothing to do in a scope does not mention it. Bodies can be checked in any order, more than once (a loop's
passes) or not at all.

- **Clones:** `AstClone` gives the copy its original's scope, in one place (`Ast::StandFor`), so no `Clone()` copies
  `_Scope`. A copy analysed again opens its own over it. `ast.Clone()` called directly carries no scope.
- **The check:** `Enter` ICEs unless the manager stands at or inside the scope's parent (`LexicalParent` for a closure's
  outer scope, which is re-parented to the module), or was written in a default value, which its callers run
  ([[spp-defaults-copied-to-use-sites]]). "Entered before it is opened": the ast was never analysed. "From
  outside where it is written": the ast holds another analysis's scope.
- **Two scopes, two asts:** a closure's outer scope (parameters, captures) is its parameter and capture group's, the
  inner one (the body) the closure's own.
- **Function instances** record the copied scope that is theirs, so `GetAstScope()` answers for an instance as for a
  template.

`ScopeTree` (owned by the compiler) holds the global scope, the `sup` blocks and `TempScopes`, and clears the
per-compile caches. `Scope::Tree()` reaches it.

**Why:** until 2026-12-24 every stage walked the scope tree in the order stage 7 had built it. A scope one stage opened
and another did not visit put everything after it one scope out, and the ICE landed in some later function. Each such
scope needed its own skip.

**How to apply:** a new ast with a scope calls `Open` once and `Enter` wherever it works inside it. Do not assign
`CurrentScope` by hand within a stage, and do not find a scope by its index in `Children`. Related:
[[analyse-an-expression-once]], [[analyse-utils-module-map]].

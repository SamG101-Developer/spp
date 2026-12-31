---
name: statics-belong-to-a-compile
description: "A static naming a compile's scopes, symbols or ids is a PerCompile<T>, emptied with the ScopeTree; no Clear function"
updated: 2026-12-31
---

A cache kept in a static that holds a scope, a symbol, a `TypeId`/`CompId` or an ast is declared as
`spp::utils::PerCompile<T>` and read with `*`. It registers itself, and `ScopeTree`'s destructor empties every one
(`EmptyPerCompile`), before the scopes are freed. What a read may work out by now is `ScopeTree::Reached`, and a read with
no scope or manager in reach finds the tree through `ScopeTree::Current`.

**Why:** the tests and the language server run many compiles in one process. Each such static had a `Clear..` function to
be called by hand from the destructor; one forgotten answers the next compile with whatever is at a freed address.

**How to apply:**
- A recursion guard (a set filled and emptied by `ScopedInsert`) does not need it.
- The interned `TypeKey`s and `CompKey`s and the substitution memos are not in it: symbols hold them, so `~Compiler` clears
  them after the tree. Nor is what is the process's own (interner, target, features, statistics).
- One tree at a time: a second made while one lives is an internal error.

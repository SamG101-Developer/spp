---
name: interned-ids-over-spelling
description: "Type-system work identifies names by interned id (NameId), never by spelling: symbol tables, maps, sets, name-vs-name compares"
updated: 2027-01-01
---

In type-system work (scopes, symbols, lookups, generics, analysis), a name is identified by its interned id:
`IdentifierAst::NameId()`, and since 2026-12-04 `TypeIdentifierAst::NameId()` (interned once at construction; `Name` is
`const`). That covers:
- symbol tables (both the variable and the type table key by `InternedId`);
- any `Map`/`Set` keyed by a name;
- every comparison of one name against another.

Never use `Val`, `Name`, `ToString()` or `ToView()` text for these. An instantiation is found by identity
(`TypeKey`/`TypeId`, the template's `Instances`), not by its spelled arguments.

To make a name again at another position, build it from the id: `IdentifierAst(pos, other.NameId())`, and the same for
`TypeIdentifierAst`. `Str(other.Val)` interns the text again; 77% of all `Intern` calls were that (2027-01-01).

**Why:** spelling is the wrong identity. A type's text includes arguments that change during analysis. The type table
was keyed by `ToView()` until scopes-simplify 3.6: instances were filed there as `Vec[S32]`, and nothing ever looked
those keys up. A bare-name string key also hashes on every lookup. The maintainer's rule (2026-12-04): always interned
ids over spelling when doing type-system work.

**How to apply:** a new table, map or comparison over names takes `NameId()`. Code that still matches by text is a
migration target, not a pattern to copy. Strings are right only for real text: file paths, output strings, and names
read from annotation text (the builtin function map). A single-site check against a fixed literal (`Name == "Self"`)
may stay ([[spelled-compares-ok-off-hot-path]]).

---
name: declared-type
description: "A declaration's type is a DeclaredType: Written (never analysed) and what it resolved to; which of Written, Get, In and IdIn to read, and why a clone copies Written"
updated: 2026-12-24
---

The type on a parameter, return, class attribute, `cmp`, comp generic parameter, `type` statement and object
initialiser is an `asts::utils::DeclaredType`, not a `Shared<TypeAst>`. It replaced the `Source.OriginalType` copies
and the separate instance ids.

- `Written`: positions (`PosEnd`, what an error points at) and whether the author wrote a generic or `Self`.
- `In(scope)`: the type, as a `TypeRef`. The normal way to read it.
- `IdIn(scope)`: its identity where it is declared; an instance answers with its own.
- `Get()`: the resolved AST, or `Written` until there is one. For what still takes an AST.

**Why:** analysis used to overwrite the written type, so each declaration kept a copy of it in its own way.

**How to apply:**
- Never analyse `Written`, or hand it to something that will: analysis caches on a type node. Copy it
  (`_DeduceMockClsType` does, as the mock's block analyses its types in place).
- `Clone` copies `Written` for the same reason: an instance's body is cloned from the untouched one, and must not see
  what the template's analysis cached.
- Use `Analyse`, not `Get()->Stage7_AnalyseSemantics`: an attribute of an instance made early is analysed before
  `Resolve`, when `Get()` is still `Written`.
- `ResolveAs` keeps an instance's id (pinning `Self` must not lose it); `Instantiate` sets it.

Related: [[type-source-span-override]], [[abstract-generic-arguments]].

---
name: alias-params-read-on-demand
description: "An alias is read when it is first looked up (Scope::FindTypeSymbol calls QueryWritten), and linked when first named (QueryTarget); no walk does either"
updated: 2026-12-30
---

What is worked out about an alias has two parts (`on_demand::DeclPart`, in `TypeStatementAst`):

- **Read** (`_AnalyseWritten`): the target followed to the class it ends at, and its parameters taken (`type B = A` with
  `type A[T] = Vec[T]` takes `[T]`). `Scope::FindTypeSymbol` asks for it (`QueryWritten`) as it returns an alias, once every
  name is declared (`on_demand::TreeToQuery`). There has been no stage 3 since 2026-12-30.
- **Linked** (`_AnalyseTarget`): the target analysed. `QueryTarget`, by whatever names the alias in a type.

One still running is found as it is so far, and the cycle check rejects the cycle. One that failed raises the same error
for each reader, reported once. A type the compiler names itself (`1_uz` is `USize`) is linked by
`StampPrecompiledTypes`, as the source need never name it; the members of a generic `sup` block are worked out before
`MakeSupInstance` copies them, as a copy has no statement to ask.

**Why:** the order of modules and declarations used to decide what an alias had when another read it (E73).

**How to apply:** find an alias through `FindTypeSymbol`. A symbol taken straight from a table, or from `GetAll*`, may
not be read yet: `LinkedScope`, `Alias->Params` and `Alias->Resolved` are then as written. A lookup can raise the
alias's own error. Related: [[alias-stamping-rules]], [[module-order-failures]].

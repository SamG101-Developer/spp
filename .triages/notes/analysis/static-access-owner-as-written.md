---
name: static-access-owner-as-written
description: "PostfixExpressionAst::Lhs keeps the A of A::f as written; read Operand() for what it resolved to; ToString prints the resolved one, which errors and symbol names show"
updated: 2026-12-31
---

A type on the left of a postfix expression (`A::f`, `Self::n`, a zero type's `None.m()`) stays as written in
`PostfixExpressionAst::Lhs`. What it resolved to is `Operand()`, which is `Lhs` itself for a value or before analysis.

- Code asking what the owner *is* reads `Operand()`; `Lhs->To<TypeAst>()` only says a type was written there.
- `ToString` prints `Operand()`, not `Lhs`.

**Why:** a comp value with no value yet (`A::f()`) is named in a symbol by its `ToString` (`MangleCompId`). Printed as
written, two modules' different `A`s would read alike. Its key no longer depends on this (`OpaqueKeyOf`, 2026-12-31).

**How to apply:** before making any expression print as written, check whether it can be part of a symbol's name.

Related: [[declared-type]], [[static-call-receiver-inference]].

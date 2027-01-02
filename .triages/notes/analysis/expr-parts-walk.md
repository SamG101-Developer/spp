---
name: expr-parts-walk
description: "expr_parts holds the one walk over an expression's children: AnyCompPart asks, ReadExpr rewrites a copy; a new node needs a case there"
updated: 2027-01-01
---

`expr_parts.cpp` has one list of what each node is made of (`PartWalk::Parts`, a switch on `AstKind`), statements and
patterns included. `AnyCompPart` asks it (comp keys, stamps, "does this name a parameter") and `ReadExpr` rewrites a copy
through it. There is no `ReadExpr` per node. Comp keys go through it too, by a `PartVisitor` of their own (`KeyWalk` in
`scope_comp_keys.cpp`): `expr_parts` keys nothing itself.

- **Names the expression declares itself are skipped**, in both: `{ let n = n + 1_u32` then `n }` reads the outer `n` once.
  What a `case` or loop condition binds is in effect for the first branch or the body, not the `else`.
- **The name left of a `::` is a namespace**, so is not a value to ask about or replace.
- **The copy has node ids of its own**, and `ObjectInitializerAst::IsWritten` is cleared in it: `T()` read as `U32()` was
  not written so, and is not E115.
- A comp value that runs code (a call, `~`, a block, a `case`) and names nothing open is evaluated when it is keyed
  (`RecordedOpaque`, `EvaluateKeyed`), in a temporary scope of its own. A loop is E77.

**Why:** 22 hand-written `ReadExpr`s and `AnyCompPart` each had a list, and what a list lacked was passed over in silence:
a block as a comp argument was keyed as naming nothing (bug 145).

**How to apply:** a new node with a child expression, type or declared name needs a case in `PartWalk::Parts`; the
`default` is for nodes with none.

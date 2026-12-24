---
name: analysed-operand-is-shared
description: "OperandRefAst holds an analysed expression so a lowering can refer to it: Stage 7 is a no-op, a clone shares it, To<T>() looks through it"
updated: 2026-12-24
---

`OperandRefAst` holds a `Shared<ExpressionAst>` that is analysed already. Its Stage 7 does nothing; every other stage
and query goes to the operand. `PostfixExpressionAst` and `UnaryExpressionAst` wrap their operand in one right after
analysing it, so a lowering that clones the operand (`MapToMethodCall`, `BuildFwdCall`, `InjectReceiver`) shares it
rather than copying the tree. A generic comp argument's value is held the same way
(`GenericArgumentAst::AnalyseCompValInPlace`): naming the argument analyses it, and so does each analysis of the type
it is written in.

- **`To<T>()` looks through a reference** (`Ast::Referred`), so `Kind()` or a raw cast is the wrong question to ask.
- **Compare with `==`, not `Equals`**: `ExpressionAst::operator==` looks through a reference on the right as well.
- **Types are never wrapped** (`OperandRefAst::Share` leaves them).
- **An instance does not see any of it**: it starts from the template's pristine body (`Source.OriginalImpl`).

**Why:** a receiver used to be cloned as written into the call's `self` argument, so a chain of 22 calls doubled per
call and took 11 GB; a `$receiver` stand-in thinned the copy until references replaced it.

**How to apply:** a lowering over an operand that is analysed holds it by reference, never by a fresh analysis of a
clone. "analysed twice" (an internal error) names a caller that does not.

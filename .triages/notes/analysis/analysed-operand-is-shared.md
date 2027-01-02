---
name: analysed-operand-is-shared
description: "OperandRefAst holds an analysed expression so a lowering can refer to it: analysis is a no-op, a clone shares it, To<T>() looks through it"
updated: 2026-12-25
---

`OperandRefAst` holds a `Shared<ExpressionAst>` that is analysed already. Its analysis does nothing; every other stage
and query goes to the operand. `PostfixExpressionAst` and `UnaryExpressionAst` wrap their operand in one right after
analysing it, so a lowering that clones the operand (`MapToMethodCall`, `BuildFwdCall`, `InjectReceiver`) shares it
rather than copying the tree. A generic comp argument's value is held the same way
(`GenericArgumentAst::AnalyseCompValInPlace`): naming the argument analyses it, and so does each analysis of the type
it is written in. Since 2026-12-25 that includes an operator expression, which was analysed on a copy while analysis
consumed its operands: the copy left a call inside it with no type, a segfault (`Box[n=own(k + 1_u32)]`).

- **`To<T>()` looks through a reference** (`Ast::Referred`), so `Kind()` or a raw cast is the wrong question to ask.
- **Compare with `==`, not `Equals`**: `ExpressionAst::operator==` looks through a reference on the right as well.
- **Types are never wrapped** (`OperandRefAst::Share` leaves them).
- **A comp argument is read from other scopes**, as its type carries it ("[false; case n == 1 { 2 } else { n }]" read
  in `Arr`'s "sup" blocks). A node's scope is found outwards from where it is asked for (`ScopeManager::ScopeOf`), so
  that reference records where the value was analysed (`AnalysedIn`) and asks its type there.
- **An instance does not see any of it**: it starts from the template's body as written (`FunctionPrototypeAst::_WrittenImpl`).

**Why:** a receiver used to be cloned as written into the call's `self` argument, so a chain of 22 calls doubled per
call and took 11 GB; a `$receiver` stand-in thinned the copy until references replaced it.

**How to apply:** a lowering over an operand that is analysed holds it by reference, never by a fresh analysis of a
clone. Nothing turns a second analysis away: the "analysed twice" internal errors that found the callers were deleted
once a full CI run hit none. To look for a new one, raise it again where analysis finds its own result already set.

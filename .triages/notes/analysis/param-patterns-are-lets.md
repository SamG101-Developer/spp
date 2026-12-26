---
name: param-patterns-are-lets
description: "A destructured parameter is a hidden parameter plus a let at the start of the body; its name is $<index>,<bound names>"
updated: 2026-12-26
---

`fun f((a, b): T) { .. }` becomes `fun f($0,a,b: T) { let (a, b) = $0,a,b .. }` (`analyse/utils/param_patterns`): in
`FunctionPrototypeAst::Stage1_PreProcess`, and for a closure at the start of its stage 7 (an expression body is made a
block). After that a parameter's `Var` is always one name.

- **The hidden name holds the names bound**, as an override has to bind the same ones (`SameSignature`), but not the
  pattern's text, so an override may add a `mut`.
- **An abstract or ffi function's body holds the `let` too**, so the pattern is checked against the type. The check that
  such a body is empty asks `FirstWritten`, not `Members.empty()`.
- **`CheckNames`** finds a name bound twice, as the parameters and the `let`s are now apart.

**Why:** a pattern was analysed over a made-up default value, and codegen never gave it the argument, so each part read
as zero and nothing was dropped (bug 85). An instance's parameters are not analysed again, so its parts had no facts
either.

**How to apply:** do not add handling of patterns to parameters; what a `let` does, they do. A test that only compiles
such a function proves little: run it (`check-drops.sh`, `param-patterns`).

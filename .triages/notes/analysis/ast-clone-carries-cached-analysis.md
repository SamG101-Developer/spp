---
name: ast-clone-carries-cached-analysis
description: "What a Clone() still copies besides syntax, and why: resolved types a comp value needs in bodies without its facts"
updated: 2026-12-30
---

What analysis decides about a node is in `BodyFacts`, found by the node's id, which `AstClone` keeps and `AstDuplicate`
(or a direct `Clone()`) does not. A few `Clone()`s still copy results held on the node: a literal's `_Type`, a postfix
expression's `_LhsType`, an identifier's and a type's stamps, `CompValue` and `DeclaredType`'s resolved halves, and the
records of declarations. A generated call or member access keeps the expression it stands for (`Source.OriginalExpr`), as
that is what its errors name.

An instance has none of its template's annotations, only what they marked (`FfiAnnotation`, `AbstractAnnotation`, ..),
as they are analysed once, on the template. A module, a `sup` block and a whole function are never cloned: `Ast::Clone`
is an internal error for them (`SPP_AST_KEY_FUNCTIONS_NEVER_CLONED`).

**Why:** a comp value is analysed once and read in other bodies, which do not have its facts. Without `_Type`, a clone of
`[None, Some(val=1)]` falls back to its first element's type, and a `None` was once emitted into a `Some` slot as zeros
(2026-10-26). Only a run shows that (`check-coercions`' `slots` case); the IR verifies either way.

**How to apply:** to make a changed copy of an expression, `AstDuplicate` it and replace parts in the copy: nothing
lowered comes along. A type held on a node (`_Type`, `_LhsType`) is in the terms it was analysed in, so must be changed
too ([[expr-parts-walk]]). Generic instances clone `FunctionPrototypeAst::_WrittenImpl`, the body as written, never an
analysed one.

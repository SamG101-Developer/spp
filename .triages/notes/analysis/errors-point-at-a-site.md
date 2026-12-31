---
name: errors-point-at-a-site
description: "An error, move, loan or join points at an asts::Site (a node or a lex::Token), not an Ast const&; Site(ptr) for a node that may be null"
updated: 2026-12-31
---

What an error points at, or a memory state, loan, drop or join keeps to point at later, is an `asts::Site`
(`headers/spp/asts/site.ixx`): a node, or a copy of a token. It converts from both, is absent by default, and compares
with `nullptr`.

**Why:** tokens are becoming plain values (`lex::Token`), so there is no node to refer to for a `ret`, a `}` or an `=`.
The node is kept as well as the position because `AddErr` narrows a call to its arguments, and a closure takes its
`gen`s back out of a type join.

**How to apply:** take `asts::Site` by value for "where", and `Ast const &` only for something that is read as a node.
Read `.Node` only where a token has been ruled out, or through `AstAs`. `Site(ptr)` is for a node that may be null.
Compare `.triages/resources/lexer-baseline` before and after such a change: `check.sh`, and `semantic_cases.py` with
`error_diff.py run-semantic`, as the gtests mostly check an error's type and not its position.

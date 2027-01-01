---
name: printers-are-round-trip-tested
description: "Ast::ToString must write out source that parses back with the same tokens; test_print.hpp checks it over the parse snippets and the std"
updated: 2026-12-31
---

`tests/compiler/test_print.hpp` prints an ast, parses that, and compares the tokens with the source's. Every
`SPP_TEST_SHOULD_PASS_SYNTACTIC` snippet goes through it, and so does every function body, parameter list, type and
default in the std (`AstToString.test_the_std_prints_as_it_is_written`). Top-level declarations have no printer:
`Ast::ToString()` says "a declaration".

**Why:** what is printed is shown in errors and is part of a symbol's name (`MangleCompId`), so a printer that drops a part
misreports a value. Parsing twice and comparing the prints does not see a dropped `mut`; comparing tokens does. A comp
value's key was its printed text until 2026-12-31; the same snippets now also check the key (`KeyProblems`).

**How to apply:** new syntax needs a snippet in `test_parse.cpp`, which then tests its printer as well. If the printed
form differs on purpose (a type written out, `else case`), allow for it in `TokensOf` or `WritesOutATypeOf`, no wider
than needed. An ast's `PosEnd` is where an error underlines to, not where its source ends: `loop x { .. }` ends at `x`.

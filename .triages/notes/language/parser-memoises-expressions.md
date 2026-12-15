---
name: parser-memoises-expressions
description: ParseExpression and ParseTypeExpression replay their result per start position; recurse through them, and key the memo on any new parser state
updated: 2026-12-15
---

`ParserSpp::_Memoised` caches what `ParseExpression` and `ParseTypeExpression` gave at each token position: a failure
(and where `_Pos` stopped), or the end position and, from the second ask on, a copy cloned out on each later ask.
Without it, alternatives that open alike each parsed what followed again, so a parse cost ~3.5x per nesting level:
`(` as parentheses then each tuple form, `a[` as generic arguments then a slice then an index, a type's `(` as
parentheses then each tuple type. 12 levels took 18-39 s; the parser fuzzer (P12.3) found it within seconds.
`tests/compiler/test_parse_nesting.cpp` holds each case 40 deep.

The cache is sound only because the result depends on `_Pos` alone: `_Glued` is never set around either call.
Skipping a repeated failure leaves syntax errors unchanged, since the expected tokens are a bitset (sorted when
raised) and the one specific error has no `£` and cannot be displaced at its own position.

**Why:** byte-exact backtracking with no memory is exponential whenever two alternatives share a prefix that
recurses.

**How to apply:** a new rule that recurses into an expression or type calls `ParseExpression`/`ParseTypeExpression`,
not `ParseBinaryExpression`/`ParseBinaryTypeExpression` directly (those are uncached). Adding parser state that
changes how an expression or type parses means adding it to the memo key. A new alternative sharing a prefix with an
existing one should get a nesting case in `test_parse_nesting.cpp`.

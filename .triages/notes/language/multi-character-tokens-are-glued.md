---
name: multi-character-tokens-are-glued
description: "The lexer emits whole tokens, longest match, whitespace only as flags; the three things the parser still joins or splits (floats, b\"x\", number suffixes)"
updated: 2026-12-31
---

Since 2026-12-31 the lexer emits whole tokens (`lexer.cpp`): a name, a number, a string with its quotes, or the longest
symbol (`<<=` is one token). One enum, `SppTokenType`, serves the lexer and `TokenAst`. Whitespace and comments are no
tokens: a token says `AfterBlank` and `AfterNewline`. A space inside a token (`: :`, `1 _u8`, `0x 1f`) is an error.

What the parser still does itself, looking at `AfterBlank`:
- **Floats.** The lexer makes none, as `p.1.0` is a nested tuple access: `ParseLiteralFloat` joins `1`, `.`, `5_f32`.
  `1 .5` is `1` then a member access.
- **Byte prefixes.** `b"x"` is the name `b` and a string that touches it.
- **Number suffixes.** A number token is all of `0x1f_u8`; `_TakeSuffix` checks and splits it (`kNumberTypes`).

`||` is two tokens (a closure with no parameters), as no symbol is spelled so. `!=` is always one, so a `!` type before
a default needs a space (`x: ! = 5`). A line break ends a `ret` or an `exit`.

**Why:** Sam's decisions: `::` is one token, so `: :` must not be accepted (2026-12-06); the rest 2026-12-31.

**How to apply:** a new symbol needs only a `TK_` kind and its spelling in `TokToString`; a new keyword a `KW_` one. If
two kinds share a spelling, the lexer gives the first in the enum, and the parser maps it (`ParseTokenRaw(kind, as)`).
Tests: `test_msc_token_boundaries.cpp`, and `ParseSpaced*` in `test_parse.cpp`.

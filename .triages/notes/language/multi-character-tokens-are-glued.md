---
name: multi-character-tokens-are-glued
description: "::", "->", "<<=" and a number's parts are written together; the parser's _Glued scope stops whitespace between the raw tokens they are built from
updated: 2026-12-06
---

The lexer emits single-character raw tokens, and the parser builds the multi-character ones (`::`, `->`, `..`,
`==`, `!=`, `<=`, `>=`, the `X=` assignments, `**`, `<<`, `>>`, `**=`, `<<=`, `>>=`) and number literals (`0x1f`,
`0b101`, `1.5`, `1_u8`, `1.5_f32`) from several of them. `ParseTokenRaw` skips leading whitespace, so until
2026-12-06 `: :`, `= =`, `- >`, `1 _u8`, `0x 1f` all parsed as their glued forms. Now a `_GlueScope` (sets
`ParserSpp::_Glued`) covers every part after the first, and `ParseTokenRaw` then skips nothing: a space between the
parts is a syntax error. A number's sign is not glued (`- 1` is `-1`); `1 .5` is `1` then a member access `.5`.

**Why:** Sam's decision: `::` is one token, so `: :` must not be accepted.

**How to apply:** a new token or literal built from several raw tokens opens a `_GlueScope` after its first part
(the body of a composed `ParseToken*` function, or after a literal's first lexeme). Tests in `test_parse.cpp`
(`ParseSpaced*`, `ParseGluedMultiCharacterTokens`).

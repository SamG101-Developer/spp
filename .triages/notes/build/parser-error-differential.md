---
name: parser-error-differential
description: a parser change that must keep syntax errors identical is checked by mutating gtest snippets and diffing two binaries' error output
updated: 2026-12-06
---

The gtests check that a syntax error is thrown, not its message, expected-token set or position, so a parser
refactor can change messages with every test still green. Check it with a differential instead: build a reference
binary from just before the change (when the change is uncommitted, put back only its edits to the one `.cpp`, build,
copy the binary, restore), then for a few hundred snippets taken from the gtests' `R"(...)"` strings, each mutated by
one inserted, deleted or replaced character (biased to identifier, number, string and operator characters), run
`spp build` in a probe project with both binaries and compare the output (strip ANSI codes and the "Updated std"
line) whenever it contains "Syntax error". About 0.4 s a build; ~70% of mutations are syntax errors. Add hand-made
cases aimed at the positions the change touches (2026-12-06: the start of a number, after a literal).

**Why:** the furthest-failure error collects every token kind tried at the furthest position, so skipping or
reordering failed attempts (a fast path, a lookup table) can silently change "Expected ..." lists.

**How to apply:** run it for any parser change that claims identical errors; a differing case is saved with both
outputs. Keep IR comparison and the parser gtests as well; this only covers messages.

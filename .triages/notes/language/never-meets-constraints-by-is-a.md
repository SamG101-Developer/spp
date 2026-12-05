---
name: never-meets-constraints-by-is-a
description: "`!` meets a constraint only through its own blocks (is-a), not because a `!` value fits any type; decided 2026-11-30"
updated: 2026-11-30
---

A generic constraint is an is-a question. `!` (`std::never::Never`) fits any type as a *value* (`AssignableCore`'s
`value.IsNever` shortcut), but meets a constraint `C` only if `C` is `!` itself or Never's own blocks extend `C`
(`type_compare::UnmetConstraint` skips `Assignable` for a `!` entry). This is the same as Rust's `!`, which implements
no trait it is not given.

**Why:** the maintainer chose it on 2026-11-30. Before, `!` met every constraint, so every constraint-gated blanket
block attached to Never. Two unordered ones (`[T: Serial]` / `[T: AutoSerial]`) were then E60 in every program.

**How to apply:** don't route constraint checks through value assignability for `!`. A call that infers `T = !`
with `T: C` now fails unless Never extends `C`. Related: [[constraint-checks-read-for-constraints]].

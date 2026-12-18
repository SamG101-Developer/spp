---
name: unary-bit-not-operator
description: "Prefix ~x is x.bit_not() (BitNot), mapped like a binary operator; logical not stays postfix .not; ~ in a comp argument folds as a call"
updated: 2026-12-17
---

`~x` is the bitwise not: a **prefix** unary operator (`UnaryExpressionOperatorBitNotAst`), unlike the logical
`x.not`, which is postfix and `Bool` only. It maps to `x.bit_not()` of the `BitNot[Ret=Self]` operator class
(`kUnMethods` beside `kBinMethods` in `operator_desugaring`, through `MapToMethodCall`), so any type with that sup
takes it, `Bool` included. On integers the call inlines to one `xor x, -1` (`tests/codegen/check-bit-not.sh`). It
binds tighter than every binary operator and applies to the whole postfix expression: `~a & b` is `(~a) & b`, and
`~x.f()` is `~(x.f())`. There is no `~=`: `BitNotAssign::bit_not_assign` is only called by name.

A unary operator reaches its operand through `UnaryExpressionOperatorAst::Operand` (set by the expression's
constructor, like a postfix operator's `Lhs`), and is read for substitution through its own `ReadExpr`, which drops
the mapped call so a substituted operand is mapped again.

In a comp argument `~` is treated as the call it maps to: `FoldCompCall` folds it where it is written, so
`A[~0_u32]` is `A[4294967295_u32]`. In a template (`A[~n]`, `n` a comp parameter) it is keyed by its spelling, as
`n.bit_not()` is: comp keys have no unary operation, so it does not fold symbolically against `A[n ^ ...]`.

**Why:** the language's logical operators are keywords (`and`/`or`/postfix `not`), and the bitwise ones are symbols
mapped to std operator classes; `~` keeps that split, with the C/Rust spelling and position.

**How to apply:** another prefix operator that maps to a method follows the same shape (an operator AST holding
`_MappedFn`, `WalksOperand` true, an entry in `kUnMethods`); `AnyCompPart` already walks into a unary operand.

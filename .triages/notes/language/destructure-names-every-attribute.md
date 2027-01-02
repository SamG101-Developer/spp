---
name: destructure-names-every-attribute
description: an object destructure names every attribute, inherited ones included, once each, or ends in ".."
updated: 2027-01-02
---

`let D(own) = d` where `D` extends a class with an attribute `b` is E47: it must be `D(own, b)` or `D(own, ..)`. The same
holds for a `case` pattern and a parameter, which become the same ast (`LocalVariableDestructureObjectAst`). One attribute
named twice (`Q(x as a, x as b)`, or `Q(x=1, x as b)`) is E14. A name two bases both declare is E56, so it can only be left to
the `..`.

**Why:** decided by the maintainer 2027-01-01 (D5 and D6 of the unification sweep). Only the class's own attributes were
checked before, so leaving out an inherited one dropped it with nothing in the code saying so.

**How to apply:** read a class's attributes with `type_members::GetAllAttrs`, never `ClassPrototypeAst::Impl->Members`, which
has only its own. A pattern the compiler writes itself needs a `..` (`LoopIterableExpressionAst` adds one).

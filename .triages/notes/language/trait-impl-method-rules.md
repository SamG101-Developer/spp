---
name: trait-impl-method-rules
description: "A method in an `ext` block matches the trait's by parameter names too (E62 otherwise); no !public on it; an inherent method of the same signature is E23"
updated: 2026-12-07
---

Three rules for a method written in a `sup ... ext Trait` block, each learned writing SPP-STL's matrix and bignum code
(2026-12-07):

1. **Parameter names are part of the match.** `Mul`'s method is `mul(self, that: Rhs)`; an impl written
   `fun mul(self, k: T)` is E62 "method does not exist on the super class", whose message does not mention the name.
   Name it `that` as the trait does.
2. **No `!public` on it** (E81 "annotation applied to invalid AST"): it is reachable through the trait.
3. **An inherent method with the same signature conflicts** (E23), even in another `sup` block: moving a method into a
   trait impl (float `sqrt` into `ComplexField`, `BigInt::pow` beside `Pow[U32]`) means deleting the inherent one.
   Callers are unchanged (`x.sqrt()` finds the trait's).

**Why:** E62 and E23 read like a missing or duplicated method, not like a naming or placement problem, and cost a
build cycle each.

**How to apply:** copy the trait method's signature, parameter names included, into the impl; drop `!public`; remove
any inherent method it replaces.

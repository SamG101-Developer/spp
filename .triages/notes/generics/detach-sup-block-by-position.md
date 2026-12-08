---
name: detach-sup-block-by-position
description: "A scope's sups list each block then its class scope, so twins share a class scope entry; detaching or moving one must take its own entries by position, not erase by value"
updated: 2026-12-06
---

A scope's direct sups hold each block followed by its class scope (`Box[Num]`: `blockA, Ser, blockB, Ser`), so two
blocks extending one class (`sup [T: Ser] Box[T] ext Ser` and the narrower `sup [T: Wire and Ser] Box[T] ext Ser`)
each have their own copy of the same `Ser` pointer. Until 2026-12-06, `DetachSupScope` and `MoveSupScopeBefore`
erased by value (`std::erase(sups, s)`), so settling the twins (`SettleExtClashes` keeps the narrowest) removed
*every* `Ser` entry: `Box[Num]` kept the narrow block's methods (`Box[Num]::save` worked) but was no longer a `Ser`,
so `Box[Box[Num]]`'s `[T: Ser]` block failed its constraint and lost `save` (E26). Seen as SPP-STL's
`Vec[Vec[U8]]::save` (`Vec[T]` and the WireScalar `Vec[T]` blocks, both `ext Serializer`).

Both now go through `sup_attachment::TakeWithClsScope`, which erases the block and the entry right after it by
position and returns them.

**Why:** the class scope after a block is not unique to it; a pointer equal to it can be another block's entry.

**How to apply:** never remove a sup entry by value; take the block's own run by position. A type with two blocks
of one super class that loses the class in a constraint check (but keeps the methods) is this family. Tests:
`TestSpecialization.test_narrower_twin_keeps_super_class_for_{nested_use,constraint}`.

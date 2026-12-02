---
name: injected-receiver-copy-is-thin
description: "A method call's self argument is a copy of its receiver; if the receiver is itself a method call, the copy's own written receiver is a $receiver stand-in, else chains grow 2^n"
updated: 2026-12-02
---

`overload_resolution::InjectReceiver` gives a method call its receiver as a `self` argument, a clone of the receiver
as written (which stays under the member access, `a` of `a.m()`). After resolution the `self` argument is the live
one: `regions::PlaceOf` reads it, the argument group checks its memory, codegen generates it; the written receiver is
only a position (and what Stage 7 resolved against). So when the receiver is itself a resolved method call, the clone
replaces that call's own written receiver with `IdentifierAst("$receiver")` at its start. Without that, each call of a
chain held every receiver below it twice and the tree doubled per call: 22 calls took 11 GB (bug-hunt 36).

**Why:** the original cannot give its receiver up instead (moved, not cloned): the open-spread per-length calls
(`_ResolveOpenSpread`) share one `Lhs`, and each resolves it.

**How to apply:** after resolution, read a method call's receiver from its `self` argument, never from under its
member access, whose receiver may be a `$receiver` stand-in in a copy. A new reader of the written receiver after
Stage 7 has to cope with that, or read `self` instead.

---
name: types-held-back-until-read
description: "Before sup blocks are matched, a type holding a call, an object or an unread class constant is recorded by its identity and not made; its declaration puts itself off and is asked for; never make one early"
updated: 2026-12-30
---

A value in a type can only be read once functions can be called, but signatures are resolved before then. Values are
read from when every block is filed (`sup_blocks::QueryHeaders`), at the end of `CompilerBoot::Declare` (`sup_attachment::StartReading`; it
was analysis until M.6b, 2026-12-28): all a value needs from later stages is asked for (`on_demand::DeclPart`).
A type whose identity holds such a value (`TypeKey::HasUnevaluated`: a call, an object, a class's constant not read yet)
is **pending** (`comp_generics::IsPending`), and no instance of it is made.

**Before `StartReading`, whatever needs one waits** (M.8e.3c, 2026-12-30): a type naming a value, or a nested type (`B::T`, found through
`B`'s `sup` blocks), calls `on_demand::WaitForReading`, which throws `NotYet`. `DeclPart` alone catches it and leaves the part to be done,
as is each part that asked for it, up to the first. So nothing after such a type runs in a header, an alias or a default, and none
checks for one. A type's arguments are taken out as they are named and solved, so `TypeIdentifierAst` puts them back when it is left this
way (`WrittenArgs`): without that, the second analysis crashed on the ones moved from. Only a block's own name cannot wait
(`sup B::T { }`, E100), as which type it is over is needed first.

After it, only a function's types hold values back (`HoldValuesBack`):
- `TypeIdentifierAst` stamps itself with the pending identity (an alias's target, not the alias), stays unanalysed, and
  is analysed again from the start later. `MakeFromId` makes nothing for one, so gives null;
- a `sup` block's header (its type, its super class, its members' types) is a part (`_HeaderPart`, on both block nodes),
  left to be done and asked for when the block is matched; a function's `$f ext FunRef[..]` block is one too, and is put off with the block it
  is in, whose header says what its `Self` is (`sup_blocks::QueryEnclosingHeader`);
- a `type` alias leaves its linking to be done, with no queue: once values can be read, the next name of it
  asks (`TypeStatementAst::QueryTarget`), or the walk of analysis does;
- a stamp naming a pending type answers a lookup on its own (`Scope::HeldBackIdOf`). Falling back to the spelling reads
  the arguments in the scope of a qualified name (`own` looked for in `std::function`), which is E26.

**A block waiting on its header is matched last** (`sup_attachment::Matching::Waiting`): running the value can need the
type's other blocks. The value runs with a matching state of its own (`QueryHeaderApart`), so what it needs settles. While it
runs, no other header is asked for just because its type is met: two headers calling one function would each be waiting
for that function's body, a false E3. One is asked for when a member it would give is looked up (`QueryHeadersFor`), so a
header that needs itself is E3, not E26.

**Only a header naming a value may wait** (M.8c.2, 2026-12-29): every block's header is asked for once before any is
matched (`QueryHeaders`, a loop that replaced stage 5's walk). Leaving all of them for the matching was tried: while a
value runs, a waiting block is only asked for by a member's name, so `Vec`'s `append` was not found (E26) for a `sup`
naming a class with `U = Vec[T]` as a default.

**Why:** made early, a type was made again under its settled identity, and whatever took the first instance kept it.
Bugs 73 to 76, 78 and 104 to 110 were all that.

**How to apply:** code running before then must take "no symbol" for a written type as "not yet", and go by its
identity. A new kind of declaration naming types before then either analyses them again as its own is analysed (as attributes and
constants do) or puts itself off. Related: [[comp-key-structural-parts]], [[generated-value-type-tests]].

**A type parameter only a value can say** (`Ty[n=dbl(2_u32)]` for `cls Ty[T, cmp n: T]`; 2026-12-30, bug 139): in
`GenericSolver::_ReadCompValues`, a header waits (`on_demand::WaitForReading`), and a function's types, which hold values
back, type a copy of the value in a `DeclPart` of its own. Decided before defaults are applied, or a signature would take
`T`'s default where an attribute infers it. The copy is analysed first: an open value (`dbl(k)`) does not fold, and an
unanalysed call has no type (an ICE, "no fact was recorded").

---
name: types-held-back-until-read
description: "Before stage 7 a type holding a call, an object or an unread class constant is recorded by its identity and not made; held_back settles its declaration after stage 6; never make one early"
updated: 2026-12-28
---

A value in a type can only be read once functions can be called (stage 7), but signatures are resolved in stages 2 to 5.
A type whose identity holds such a value (`TypeKey::HasUnevaluated`: a call, an object, a class's constant not read yet)
is **pending** (`held_back::IsPending`), and no instance of it is made:
- `TypeIdentifierAst` stamps itself with the pending identity (an alias's target, not the alias), stays unanalysed, and
  is analysed again from the start later. `MakeFromId` makes nothing for one, so gives null. A bare alias name waits the
  same way: marked analysed, nothing would ask for its target again (a false E3 for `W::call`);
- a function queues its stage 6 with `held_back::HoldBack` (through its `$f ext FunRef[..]` block);
- a `type` alias puts its linking off (`DeclPart::PutOff`), with no queue: from stage 7's values on, the next name of it
  asks (`TypeStatementAst::AskTarget`), or stage 7's walk does;
- `SettleAll` runs the queue after every other stage 6. `Settle` runs one entry sooner, when a value being worked out
  calls that function;
- a stamp naming a pending type answers a lookup on its own (`Scope::HeldBackIdOf`). Falling back to the spelling reads
  the arguments in the scope of a qualified name (`own` looked for in `std::function`), which is E26.

A written `sup` block's head and super class are exempt (`held_back::MakeInHeader`), as they are matched while blocks are
attached: bug 107, step M.6 of the plan.

**Why:** made early, a type was made again under its settled identity, and whatever took the first instance kept it.
Bugs 73 to 76, 78 and 104 to 110 were all that.

**How to apply:** code running before stage 7 must take "no symbol" for a written type as "not yet", and go by its
identity. A new kind of declaration naming types before stage 7 either analyses them again in stage 7 (as attributes and
constants do) or holds itself back. Related: [[comp-key-structural-parts]], [[generated-value-type-tests]].

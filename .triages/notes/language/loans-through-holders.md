---
name: loans-through-holders
description: "A borrow rooted at a holder of loans (GenOnce frame, closure, generator, borrow binding) also holds what the holder borrows: memory_state::Lend, regions::Reached"
updated: 2026-12-22
---

A place can be rooted at a holder of loans and not at the variable it reaches: a `GenOnce` read (`v[mut i]`) is a
place in its hidden frame (`regions::PlaceOf`, an opaque `res` step under the frame), and a `res` of a named generator
is one in the generator. Three rules make every borrow check see through a holder:

- **A loan made on a holder also holds the holder's loans.** `memory_state::Lend` adds the loan and gives its holder
  a copy of each loan the root holds. Each copy is reached through the same steps (`regions::Reached`), so
  `self.slots[mut i].val` borrows into its slot, not all of `slots`. Copies are made as the new loan is
  (`Pending`, `Yielded`): a copy describes its new holder. Borrow bindings, closure captures, `res` holders and
  coroutine pins all go through it. `TransferLoans` clears `Yielded` for the same reason: a yield moved into a closure
  or a future (`async k(&v[0])`, whose prelude `$2 = &v[0]` is captured) is held by that holder, and acts as it does.
  A future acts at once, and a closure when it is called.
- **A call argument is checked by its place's root.** `FunctionCallArgumentGroupAst` holds the root's loans
  (`HoldLoansOf`) at the argument's own mutability: a `&` of a frame holding a `&mut` only reads through it.
- **A temporary still borrowed from past its region is kept** ([[temporary-regions-release-loans]]).

**Why:** phase 6 of N14.16 (2026-12-22) rooted `GenOnce` reads at their frames, and every check that looked one level
deep stopped seeing `v`: 35 gtests went red (index overlap, nested argument borrows, yields, futures). Fixing each
check one at a time gave five patches. These three rules replaced them, and also fixed
`test_invalid_nested_argument_mutably_borrows_the_owner_of_a_parenthesised_element_borrow`, which had been red with a
Todo.

**How to apply:** a new holder kind (anything that keeps loans for the borrows it reaches) adds its loans with `Lend`,
never by copying loans by hand. A check comparing places compares through the root's loans, never against the name
written.

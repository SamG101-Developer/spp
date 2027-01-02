---
name: local-holder-moves-transfer-loans
description: Moving a loan holder within its frame hands its loans on; E85 for a holder is only for moves that escape (MoveDest)
updated: 2027-01-02
---

A value holding loans (a generator or closure that borrowed, a future, a variant a generator yielded) may be moved
within its frame. The receiver takes the loans over, so moves and `&mut` uses of the borrowed value are still checked
against it. The in-frame moves are a `let` by name, assignment, a `case` taking its subject, calling a `FunMov`, and
a destructure's binding (which shares a copy, `loan_utils::ShareLoans`), and since 2027-01-02 a call's argument
([[calls-hand-on-what-they-are-given]]). E85 for moving the holder itself is only for
a move that escapes (`mem_utils::MoveDest::kEscapes`, the default): `ret`, `gen`, an object
initialiser, a capture. It still allows a borrow-typed holder and `Yielded` loans. E85 for moving the *borrowed value*
while a loan is live (`borrows::ConflictWith`) is a separate rule, unchanged.

**Why:** the old rule refused every move of a holder except assignment, so `let h = g` failed while `h = g` passed,
and `case r of` over `std::dynamic::downcast_mut`'s `&mut T or None` was refused (2026-11-30).

**How to apply:** a new site that moves a value passes `.Dest = MoveDest::kStaysInFrame` to `ValidateSymbolMemory`
only when its receiver takes the loans (`TransferLoans`/`ShareLoans`) or ends them. Anything else stays the default.

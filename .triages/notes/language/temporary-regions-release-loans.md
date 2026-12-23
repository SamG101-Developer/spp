---
name: temporary-regions-release-loans
description: "A temporary ended by its statement's region, or a case condition's temporary, releases its loans there; one still borrowed from past the region lives on to its scope's end"
updated: 2026-12-22
---

`drop_utils::TemporaryRegion::End` drops each temporary its statement declared and releases its loans
(`memory_state::ReleaseLoans`), as `ReleaseOwnedLoans` does for a scope's locals at its end. A `case` releases its
condition's temporaries' loans after the branches join (`case_utils::ValidateInconsistentMemory`). The exception is a
temporary still borrowed from past the region, found as a fixpoint: a loan rooted at it (`RootOf(loan) == sym`) held
by something outside the region, or by another kept temporary. So a `GenOnce` frame whose borrowed yield is kept in a
`let` (`let x = v[i]`) is kept, and so is the forward frame (`v.fwd_mut()`) the index frame borrows. A kept temporary
is neither dropped nor released, and lives to its scope's end ([[gen-once-frame-lifetime]]).

**Why:** before 2026-12-22 the loans of a temporary stayed after it was dropped. With `GenOnce` reads becoming hidden
frame temporaries, every such read in a branch left a loan behind that one branch had and the other did not, reported
as inconsistently escaping (`biguint.spp:210`, `hash_map.spp:432` in SPP-STL). The first fix kept only frames with a
held `Yielded` loan, and released the forward frame under a kept index frame.

**How to apply:** code that ends a value before its scope does (a new temporary kind, an early drop) releases its
loans at the same point. A temporary that has to outlive its statement needs a loan rooted at it held outside the
region, or has to be a named local. Frames declared in an outer scope (`CompilerMetaData::FrameHome`) are not in an
inner statement's region at all, and end with that scope.

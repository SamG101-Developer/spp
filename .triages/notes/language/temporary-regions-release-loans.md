---
name: temporary-regions-release-loans
description: "A temporary ended by its statement's region, or a case condition's temporary, releases its loans there; a generator whose yield is still borrowed lives on to its scope's end"
updated: 2026-12-22
---

`drop_utils::TemporaryRegion::End` drops each temporary its statement declared and releases its loans
(`memory_state::ReleaseLoans`), as `ReleaseOwnedLoans` does for a scope's locals at its end. A `case` releases its
condition's temporaries' loans after the branches join (`case_utils::ValidateInconsistentMemory`). The exception is a
temporary that a `Yielded` loan held outside the region is rooted at (`RootOf(loan) == sym`): a `GenOnce` frame whose
borrowed yield is kept in a `let` (`let x = v[i]`). It is neither dropped nor released, and lives to its scope's end
([[gen-once-frame-lifetime]]).

**Why:** before 2026-12-22 the loans of a temporary stayed after it was dropped. With `GenOnce` reads becoming hidden
frame temporaries, every such read in a branch left a loan behind that one branch had and the other did not, reported
as inconsistently escaping (`biguint.spp:210`, `hash_map.spp:432` in SPP-STL).

**How to apply:** code that ends a value before its scope does (a new temporary kind, an early drop) releases its
loans at the same point. A borrow that must outlive a temporary has to be a `Yielded` loan rooted at it, or the
temporary has to be a named local.

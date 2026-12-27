---
name: resume-ends-mut-yields
description: "A second g.res() ends every borrow the generator yielded before, & and &mut (E5/E8 on later use): a Yielded loan on the generator, ended by the next resume"
updated: 2026-12-27
---

`PostfixExpressionOperatorKeywordResAst::Stage8_CheckMemory` tracks a borrowed yield as a loan (since M6.1, which
replaced `AstYieldedMutBorrowHolders`/`HoldsMutBorrow`):
- **Recording:** a resume of a named generator whose yield type is a borrow, bound to a name
  (the value's holder, [[values-hold-their-loans]]), adds a `Loan` on the generator with `Yielded = true`, held by that name, and
  the name gets copies of the generator's own loans (`memory_state::Lend`, also `Yielded`): a yield may point into
  what the generator borrows (`gen &self.s`), so moving that owner is refused while the yield is used. The copies are
  rooted at that owner, not at the generator.
- **Invalidating:** the next resume finds each holder of a `Yielded` loan rooted at the generator, calls
  `MovedBy(res)` on it and releases **every** loan it holds (`ReleaseLoans`), so the copies go too. A
  later use is then E5, or E8 when the resume was in a branch or loop that might not run. Loans live in the body's
  flow, so snapshots carry and join them like any other.
- **Every borrowed yield** is tracked, `&` as well as `&mut` (since 2026-12-01, the maintainer's decision): a `&`
  yield may point into the generator's frame (`gen &a` of a local, which iteration needs), which the resume moves on or
  finishes. `test_invalid_memory_use_ref_borrow_after_the_next_resume` pins it. Dropping or moving the generator also
  ends it (a recorded conflict, E85 on a later use).
- **Reassigning the holder** releases every loan it holds, `Yielded` ones included (`assignment_statement_ast.cpp`).
  A binding holds one value, so its loans end together, as on a drop or a move.

**Why:** until 2026-12-23 both places filtered by `Yielded`: the resume ended only loans rooted at the generator (not
the copies, rooted at the owner), and assignment kept `Yielded` loans (a filter added before anything set the flag).
A binding rebound to another generator's yield kept the old loans: false E5 when the old generator was resumed, false
E85 when its owner moved, and copies piling up in loops. Pinned by the `test_valid_yield_rebound_to_another_generator_*`
and `test_valid_yield_ended_by_a_resume_then_rebound_*` tests.

**How to apply:** never end part of a holder's loans by a flag; end the holder's loans whole (`ReleaseLoans`,
`TransferLoans`).

**Not covered:** a borrow copied on out of the holder (`e2 = e1` in a case branch), and unnamed generators.
Related: [[generator-gen-done-sentinel]], [[affine-ownership]].

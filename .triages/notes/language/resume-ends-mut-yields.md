---
name: resume-ends-mut-yields
description: "A second g.res() ends every borrow the generator yielded before, & and &mut (E5/E8 on later use): a Yielded loan on the generator, ended by the next resume"
updated: 2026-12-02
---

`PostfixExpressionOperatorKeywordResAst::Stage8_CheckMemory` tracks a borrowed yield as a loan (since M6.1, which
replaced `AstYieldedMutBorrowHolders`/`HoldsMutBorrow`):
- **Recording:** a resume of a named generator whose yield type is a borrow, bound to a name
  (`mem_utils::AssignmentTargetSymbol`), adds a `Loan` on the generator with `Yielded = true`, held by that name, and
  the name shares the generator's own loans (`ShareLoans(.., yielded = true)`): a yield may point into what the
  generator borrows (`gen &self.s`), so moving that owner is refused while the yield is used.
- **Invalidating:** the next resume removes the generator's `Yielded` loans and calls `MovedBy(res)` on each holder. A
  later use is then E5, or E8 when the resume was in a branch or loop that might not run. Loans live in the body's
  flow, so snapshots carry and join them like any other.
- **Every borrowed yield** is tracked, `&` as well as `&mut` (since 2026-12-01, the maintainer's decision): a `&`
  yield may point into the generator's frame (`gen &a` of a local, which iteration needs), which the resume moves on or
  finishes. `test_invalid_memory_use_ref_borrow_after_the_next_resume` pins it. Dropping or moving the generator also
  ends it (a recorded conflict, E85 on a later use).
- **Reassigning the holder** releases its loans except the `Yielded` ones (`assignment_statement_ast.cpp`, the
  `not loan.Yielded` filter), so the next resume still finds them; a name rebound since is a new symbol, holding
  nothing.

**Not covered:** a borrow copied on out of the holder (`e2 = e1` in a case branch), and unnamed generators.
Related: [[generator-gen-done-sentinel]], [[affine-ownership]].

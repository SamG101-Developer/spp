---
name: resume-ends-mut-yields
description: "A second g.res() ends every borrow the generator yielded before, & and &mut (E5/E8 on later use); how it is tracked, and the variant-typed holder trap"
updated: 2026-12-01
---

Since 2026-09-28, `PostfixExpressionOperatorKeywordResAst::Stage8_CheckMemory` works like this:
- **Recording:** when a resume of a named generator yields `&mut` and is bound (`meta->AssignmentTarget`), the target's
  name is recorded in `MemoryState::AstYieldedMutBorrowHolders` on the generator's symbol. `MemoryState` is the part
  snapshots copy, so it merges across branches and loops.
- **Invalidating:** the next resume calls `MovedBy(res)` on each holder. A later use is then E5, or E8 when the resume
  was in a branch or loop that might not run.
- **Every borrowed yield** is tracked, `&` as well as `&mut` (since 2026-12-01, the maintainer's decision): a `&`
  yield may point into the generator's frame (`gen &a` of a local, which iteration needs), which the resume moves on or
  finishes. `test_invalid_memory_use_ref_borrow_after_the_next_resume` pins it. The loan is on the generator, so
  dropping or moving the generator also ends it (E85 on a later use), and the binding shares the generator's own
  loans, so moving what a `&self` generator borrows is refused while the yield is used.

**Trap:** a bound resume result is typed `&mut T or GenDone`, not `&mut T`. So "is this holder still a &mut" has to look
through variant members (`HoldsMutBorrow`). A top-level `Conv` check silently disabled the whole feature. That guard
exists so a name rebound since the resume (`let x = 5`) isn't ended.

**Not covered:** a borrow copied on out of the holder (`e2 = e1` in a case branch), and unnamed generators.
Related: [[generator-gen-done-sentinel]], [[affine-ownership]].

---
name: values-hold-their-loans
description: "What a value borrows is held by the value while it is worked out (memory_state::HeldValue, meta.Value), and passes to its target when taken; a skip or exit ends it, and what calls hold"
updated: 2026-12-27
---

The value of a `let`, an assignment, a `ret` or an `exit` is a `memory_state::HeldValue` while the memory check is on it
(`CompilerMetaData::Value`). Everything it borrows is lent to `Value->Holder`: a call's pins, captures, a `res`, an
`await`, and what a named holder moved or copied into it held (`mem_utils::PassLoans`).

- **Who the holder is.** For a `let`, the binding itself (nothing can name it yet). For an assignment or an `exit`, a
  hidden symbol of the target's name and type. For a `ret` there is none: `Leaves` refuses any loan.
- **An ordinary holder.** Its loans are seen by every check, so a borrow is lent only once the call making it runs (after
  its last argument: `self.slice_mut(0, self.max_len())`), and only after the check of that borrow itself.
- **Taking it** ends the target's old loans, then passes the value's on (`PassTo`). Until then the target keeps its own, so
  a conflict with them is recorded (`HeldValue::Replaces`) and raised only if an edge leaves the old value to be used.
- **An edge** (`skip`, `exit`) ends the loans of every value (`FlowState::Values`) and call (`FlowState::Calls`,
  `Loan::InCall`) begun inside the loop it leaves. An `exit`'s own value first passes to its loop's (`LoopFrame::Value`),
  not to whatever `meta.Value` is where the `exit` is written.
- **A copied holder shares** its loans (`let d = c` of a `FunRef`): both hold them. A moved one hands them over.

**Why:** loans used to go straight to the target, marked `Pending`, with the old ones ended first. That was a use after free
(98) and a false refusal (97), and holders missed by a second walk over the value were five more (99 to 103).

**How to apply:** an ast that builds a value from others calls `PassLoans` after moving each part in. One that gives a value
to something new opens a `HeldValue`. `LoopFrame`s move when a nested loop is checked: keep an index, not a pointer.

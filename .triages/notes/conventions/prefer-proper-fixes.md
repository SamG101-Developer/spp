---
name: prefer-proper-fixes
description: "Before proposing any fix, look for the root cause and the broader fix covering the whole family, removing other workarounds it makes redundant; only a tiny local guard may stay a patch"
updated: 2026-12-01
---

Always favour the proper fix, even when it means a deeper or architectural change. Don't settle for a band-aid that
covers only the reported shape.

**Why:**
- 2026-09-28, comp-generic array sizes. I deferred only arithmetic sizes in templates and left `case` sizes
  crashing. The maintainer: "go ahead with the proper fix, not just the bin-op bandaid. always favour the proper fix
  even if its a deeper, potentially architectural change".
- 2026-11-28, identical call-bound `sup` blocks were never E60. I first proposed comparing the blocks' call-bound
  parameters by position. The maintainer said it "sounds like a bit of a workaround", and asked for the deeper fix
  for the whole family: block grouping by `TypeId` instead of by the `IsWithin` relation. Their standing rule: always
  check whether a workaround has a deeper, more complete fix.
- 2026-12-01, feature-freeze bug fixing: identify why it happens, fix the root cause (it may spread to other areas),
  then remove the patches it makes redundant ("code reduction is always good"), and test every sibling position: a
  closure call crashing as a loop condition must also be tried as a `case` condition and anywhere else a `Bool` is
  read (the left of `.not()`, ...).

**How to apply:**
- Every time, before proposing a fix: find the actual cause. Then ask what family of bugs that cause produces, and
  whether one broader fix covers the whole family.
- If so, it should also remove the other workarounds and special cases the family grew (dead guards, duplicate
  checks, shape-specific branches). List them in the report.
- A tiny local guard (one flag check, a null guard) is acceptable as a patch, but only once the cause has been
  checked and the broader fix ruled out or reported.
- Offering the narrow version as an option is fine, but recommend the proper one and do it by default.
- Add tests for every sibling site of the construct, not just the reported one: each other position the same
  expression shape can appear in (conditions of `loop`/`case`/`if`-like forms, operands, arguments, statements).
- Still run the usual verification (std, ./project, gtests), since deeper changes carry more risk.

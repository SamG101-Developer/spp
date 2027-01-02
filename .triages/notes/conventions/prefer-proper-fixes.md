---
name: prefer-proper-fixes
description: "Before proposing any fix, map every path that reaches the crash, fix the root in one place covering them all (removing redundant workarounds), and unit test every path; 2-3 bugs of one family mean stop and look for the deeper cause"
updated: 2027-01-01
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
- 2026-12-12, `Arr[Void, n]` crashing codegen. I rejected `Void` elements at array literals and at written types,
  and left a substituted `Arr[T, n]` with `T = Void` as a known gap. The maintainer: "this is the same issue so it
  should all be caught in one place really (and tested), otherwise we just have another path to the same crash. in
  the future, assess all ways a crash is reached, and fix at the root, and then unit test all paths." Even that one
  check was still "patchy": the root was the representation (`Void` lowered to llvm `void`), shared by every other
  `Void` crash too, so the fix became lowering `Void` as a zero-sized type ([[void-is-zero-sized]]), with no
  rejection at all. When the same kind of crash keeps coming back, step back and look at the whole family across
  every AST before placing another check.
- 2027-01-01, comp value keys. Bugs 153 to 156 and 160 were one family, each fixed where it showed, and `expr_parts.cpp` grew
  from 496 to 774 lines. The maintainer: "why not uniform 1 place its determined and works everywhere? im starting to see
  multiple bugs of the same family so might be time to take a step back, and find the deeper proper fix, remove
  patches/workarounds, and simplify code". The cause was that keying a value also ran it, by two sets of rules.

**How to apply:**
- **Two or three bugs of one family: stop.** Before the next fix, look for the cause they share, and propose that with what it
  lets go. Signs: a new exception to a rule added last time, the same thing treated differently in two places, one file
  growing with each fix.
- Before proposing a fix, list every way the crash or bad state can be reached: written in source, built by the
  compiler, substituted by an instantiation, folded at comp time, inferred from a literal. Probe each one.
- Put the check at the one point all those paths go through (for a type, where it is made or instantiated, not each
  place that writes one). A per-site check that leaves a path open is a band-aid, and "a known gap" is not an
  acceptable end state for a crash.
- Add a unit test for every path in the list, each reaching the crash differently.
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

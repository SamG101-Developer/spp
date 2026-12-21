---
name: variant-phis-hide-pointer-payloads
description: "A phi of whole variants keeps the tag from jump threading and turns a reference payload into an integer; InstCombine won't split a multi-use aggregate phi"
updated: 2026-12-20
---

A variant lowers to `{ i64 tag, [N x i64] payload }`, so the payload cells are integers. A *whole* variant in a phi
causes two losses. First, the tag stays a runtime test: the caller's `case` extracts it from the phi and compares it,
though every incoming edge set a constant. Second, a pointer payload goes through `ptrtoint`/`inttoptr`, loses its
provenance, and its loop keeps an extra pointer induction variable (or never vectorises).

The phi comes from two places:
- **codegen joins:** `res()` (fixed 2026-11-09 with `StoreVariant` into one slot), `case` used as an expression
  (`case.phi`) and loop exit values (`loop.phi`).
- **any function or `cor` with several `ret`/`gen` exits** returning a variant: SimplifyCFG merges the returns into
  `%common.ret.op = phi %Var`, and inlining moves that phi into the caller. Every `Opt`-returning std lookup hits this
  (HashMap `get_ref`: ~5 of 46 instructions).

LLVM never splits the phi: `visitExtractValueInst` calls `foldOpIntoPhi` without `AllowMultipleUses`, which bails
unless all the phi's users are identical, and the tag extract and the payload extract differ.

Fixed 2026-12-20 without a layout change: `llvm_pass_aggregate_phis` (`AddAggregatePhiPasses`, at the peephole point
beside mem2reg) splits each aggregate phi whose users are all `extractvalue` into one phi per field read (at most 8).
Each field comes from `FindInsertedValue` on the incoming value, or an `extractvalue` at the end of the predecessor.
InstCombine and jump threading then remove the tag test, `foldIntegerTypedPHI` turns the payload back into a `ptr`,
and the extra induction variable goes. A bounds check on a returned `Opt[USize]` index still stays, which is an LLVM
23 gap (U33 in `../../upstream-watch.md`). The check is `tests/codegen/check-aggregate-phis.sh`.

**Why:** the variant is a first-class aggregate value, and LLVM's scalar passes only see through `extractvalue` of an
`insertvalue` or a constant, not of a phi with several different users.

**How to apply:** a phi left whole has a user other than `extractvalue` (a `ret`, `store` or call of the whole
value) or reads more than 8 fields. Look for `phi %<type>` in `lto.ll`. `StoreVariant` into one slot still suits a
codegen join.

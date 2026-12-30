---
name: sup-attach-fixed-point
description: "Sup attachment is a memoised lazy query since 2026-09-15; inline constraint checks against a half-built graph were the old module-order bug, and the deferral/prune machinery is gone"
updated: 2026-12-30
---

Since 2026-09-15 (design change 5, `.triages/docs_closed/generic-design-roadmap.md`), `sup_attachment::AttachSpecificSuperScopes`
attaches a scope's sups **once** (`Scope::Sups`: pending, matching, settled; matching is set *before* attaching so a
cycle sees a partial list instead of recursing) and checks each generic constraint **inline**. From `sup_attachment::StartReading` on,
`Scope::OnSupScopesRead` (called from `GetSupScopes()` and the two sup-search helpers in `scope.cpp`) attaches a scope's
sups the first time anything reads them, unless they are being matched already.

**A cycle is asked again** (2026-12-28, bug 111): a read of a type still matching gets what it has so far and is noted
(`sup_attachment::HalfRead`). A block refused after such a read is kept (`Matching::Refused`), and matched again once what
it read has changed, until nothing new attaches; every type being matched settles together, when the first is done. So
block order makes no difference, and blocks that only justify each other do not apply (the maintainer's rule). A
`GetSupScopes` answer that met a matching scope is not reused, or the next reader would not be noted. A block whose header names a value waits until the rest are matched:
[[types-held-back-until-read]].

**File, headers, then read** (2026-12-30, M.8e.3a): `sup_blocks::FileBlocks` files every block by its name's head alone, then
`AskHeaders` works each header out, then `StartReading` lets reads attach, make instances and work values out
(`comp_generics::CanReadValues` is that switch). Turned on before the headers, a header can run a value whose methods are
in blocks not matched yet: std fails with E26 on `RawBuf`'s own.

`DeferredSupConstraint` and `PruneUnsatisfiedSupConstraints` are gone. The sweep still repeats to a fixed point:
attaching a constrained sup instantiates the substituted type, creating scopes the sweep must visit.

**Why:** checking inline *without* the lazy read failed std in 13/13 module orders (E62 `view.spp:260`, E51, E26, the
error moving with the order). That was the old CI-only bug: 3 of 8 orders failed before the 2026-09-07 deferral fix.
With the lazy read, 13/13 orders pass and the IR and object symbols are identical to the deferred version. That 13/13 no longer holds: see [[module-order-failures]].

**Mocks attach on first read** (2026-11-01): the sweep skips a `$` mock, because 40,554 of 42,229 were never read, and attaches one when it is. Since 2026-12-02 that is the same hook as the sweep's: `Scope::OnSupScopesRead` stays installed from the sweep's start until the tree is destroyed (`sup_attachment::StopAttachingOnRead`), with its own manager and a fresh `kAttachSupScopes` meta, and `GetDirectSupScopes` calls it only for a scope not settled (`SupsDeferred` and `OnDeferredSupsRead` are gone). A scope whose super scopes are built by hand must be marked settled (a closure's mock is), or its first read attaches it, which starts the list afresh. `./project` went from 3.04 s to 2.86 s (median of 40 pairs, 95% range 0.115-0.220 s) with identical IR.

**How to apply:**
- The hook holds only the tree; `ScopeTree`'s destructor clears it (`StopAttachingOnRead`), as the test harness runs
  many compilations in one process. Never leave it installed past its tree.
- The memo is a state on the `Scope`, not a `Set<Scope*>`: scopes are freed in Stage 9.5 and addresses are reused
  ([[scope-defined-in-can-dangle]]). A copy (clone) does not inherit it.
- A new direct read of `DirectSupScopes`, at any stage, bypasses the hooks and can see a deferred mock's empty list; go through `GetDirectSupScopes()` or `GetSupScopes()`.
- To prove an order bug, add a temporary seeded `std::ranges::shuffle` to `utils::files::GlobSpp` behind an environment
  variable and sweep seeds (reordering files on disk does nothing, since `GlobSpp` sorts). Compare the generated IR
  with [[spp-ir-diff-verification]].

See [[e60-double-extension-order-dependent]], [[spp-perf-hot-path]].

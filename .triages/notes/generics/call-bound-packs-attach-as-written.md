---
name: call-bound-packs-attach-as-written
description: "A sup block's pack only a call binds (type or cmp) is attached as written, like a single call-bound parameter; only a block whose head names its pack gets an instance at attach"
updated: 2026-12-01
---

Attachment makes a block instance (`MakeSupInstance`) when the match binds the block's parameters, and also for a block
over a pack (`sup [..Items] Tup[Items]`), which stands for every element list at once. That second case is
`DoesSupHeadNameAPack`: the head names the variadic parameter. A pack only a call binds (`sup [..Ts] A ext
Taker[Tup[Ts]]`, `sup [cmp ..ns: U32] A ext Taker[Tags[ns]]`, see `sup_blocks::CallBoundParamsOf`) is not one: the
block is attached as written, as a single call-bound parameter's is.

**Why:** until 2026-12-01 any declared pack forced an instance, here with nothing bound. Re-reading its variable types
named each method's mock through the owner (`main::A::$take`, `TypeSymbol::FqName`), which does not resolve before the
template block is attached: E26 on `$take`, for type and cmp packs alike.

**How to apply:** an owner-qualified mock name is right only for a block attached as itself; a needless instance of a
block is the bug, not the naming. Tests: `AstSupPrototypeExtensionAst.test_valid_call_bound_{type,comp}_pack`.
Related: [[narrower-overload-wins]] (call-bound parameters).

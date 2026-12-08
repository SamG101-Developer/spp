---
name: call-bound-param-growing-output-e109
description: "A block never attaches to a type naming its own call-bound params (Box[n + m] inside sup [cmp n, cmp m] Box[n] ext Add[Box[m], Box[n + m]]); attaching did, endlessly (E109)"
updated: 2026-12-06
---

Until 2026-12-06, a block whose call-bound parameter appears in a super class bigger than its head was E109
(polymorphic recursion) as soon as it was declared, with no use and no call: `sup [cmp n: USize, cmp m: USize] Box[n]
ext Tr[Box[n + m]] { }`, also the type form `sup [A, B] Wrap[A] ext Add[Wrap[B], Wrap[(A, B)]]` (reported at
`cls Tup`). Found on SPP-STL's `Arr + Arr` (`Arr[T, n] ext Add[Arr[T, m], Arr[T, n + m]]`).

The cycle: `MakeSupInstance` analyses the block's super class, which makes `Box[n + m]` (or `Box[2 + m]` in an
instance); `FindOrMakeClsInstance` attaches that type's sups at once, and the same block matches it with `n := n + m`,
so its super class names `Box[n + m + m]`, and so on. Making attachment lazy would not end it: the sweep visits every
scope, instances made during it included.

The fix is `sup_attachment::NamesOwnCallBoundParam`, checked first for each block in `AttachSpecificSuperScopesImpl`:
a block does not attach to a type naming one of its own call-bound parameters (`ParamsNamedBy` against
`sup_blocks::CallBoundParamsOf`, the template's ids, which instances share). Such a type can only exist inside the
block, and means something only once a call binds the parameter; the concrete type the call makes is attached as
usual. Other blocks still attach to it.

**Why:** a call-bound parameter has no value before a call ([[call-bound-packs-attach-as-written]]), so a type built
over it is a placeholder; Rust accepts the same shape (`impl<const M> Add<[T; M]> for [T; N]`).

**How to apply:** a deeper E109 from a block's own super class is this family; cut it at what attaches, not by raising
the depth limit. Tests: `AstSupPrototypeExtensionAst.test_{valid,invalid}_call_bound_{comp,type}_param_grows_*`.

---
name: method-inherited-params-not-positional
description: "A method's group holds its sup block's params (IsInherited) before its own optional/variadic ones; positional generic args and GetVariadicParam skip them"
updated: 2026-11-28
---

`FunctionPrototypeAst` (pre-processing, in a `sup` block) copies the block's generic parameters into each method's group,
marked `IsInherited` and sharing their `ParamId`s, inserted **after the method's own required parameters but before
its own optional and variadic ones**. So in `sup [cmp ..xs: U32] T2[xs] { fun f[cmp ..ys: U32] }` the method's group
is `[xs, ys]`: two variadics, the inherited one first.

The receiver binds inherited parameters; a call writes only the method's own. Two places used to miss this, so
`T2[2_u32, 8_u32]().f[3_u32, 1_u32]()` gave the arguments to `xs` and left `ys` empty (fixed 2026-11-28):
- `type_resolution::ParamsBoundByArgsIn`: a positional argument skips an `IsInherited` parameter.
- `GenericParameterGroupAst::GetVariadicParam`: the group's own variadic, never an inherited one. Its callers all
  mean "the pack the trailing positionals go to".

**Why:** with an inherited scalar the bug hid, as a required own parameter sits in front of it; only an own optional or
variadic parameter came after an inherited one.

**How to apply:** anything walking a method's generic group for what a call wrote skips `IsInherited` parameters.
Keyword arguments still look an inherited parameter up by name. See [[variadic-pack-model]].

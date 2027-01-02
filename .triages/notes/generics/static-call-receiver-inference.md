---
name: static-call-receiver-inference
description: "Vec::from(&[1, 2]) infers Vec[S32]: the callee defers a bare template receiver, the call solves each block's method, writes the receiver and re-analyses"
updated: 2026-12-24
---

A static call on a generic class written without its arguments (`Vec::from(&[1_s32, 2_s32])`,
`Range::between(0_uz, 3_uz)`) infers the receiver from the call's arguments, in two phases inside the call:
1. **Deferral.** `PostfixExpressionAst::Analyse` marks a call's static-access callee (`StaticAccessUse`, a fact). If that
   callee's receiver type raises E72 and was written with no arguments, it is deferred: `PostfixExpressionAst::Lhs`
   always stays as written, and the type it resolved to (`Operand()`) is left unset (`IsReceiverLeftToCall`), and the member check is skipped. The bare template only has its unconditional blocks attached,
   so `Vec::from` (in `sup [T: Clone] Vec[T]`) is not found on it.
2. **Inference.** The call analyses its arguments with no expected types, then
   `overload_resolution::InferTemplateReceiver`:
   - solves each `NormalSupBlocks` block's method of that name like a free function (`BindSlots`, `InferAllGns`),
     without instantiating anything. A method inherits its block's parameters, sharing their `ParamId`s, so the
     solution binds them.
   - drops a block on a recognised rejection, or on an argument its parameter cannot take (`FindMisfitSlot`: a
     generic-naming parameter whose shape it does not match, by the solver's own rule `generic_inference::MatchGiven`
     without constraints, or a concrete parameter it is not assignable to);
   - substitutes the solution into the block's pattern: that is the receiver. One distinct result is the receiver,
     more than one is E130, none leaves E72.
3. **Resolution.** `_InferStaticReceiver` gives the callee that type (`InferReceiverAs`), analyses the callee again, and the call
   resolves as if the receiver had been written. Attachment, constraints, instantiation and codegen are the normal
   path. With no result, the callee is analysed as written, no longer deferred, so its E72 is reported, unless
   there was **one candidate method and an argument misfit**: then that is raised as E1 (since 2026-12-19). A `Res`
   passed where `SymKey[A]` is wanted (a missing `?`) used to read as "A not inferred". With several candidates E72
   stands; a variant member naming nothing (`None` for `Opt[T]`) matches, so it stays E72 too.

**Traps:**
- `ValidateArgsMatchParams` on the uninstantiated method rejects a closure given for an unbound `F` ("expected `F`,
  found `$closure`"). It is for an instantiated method, so only concrete parameters are checked here.
- Arguments are analysed with no expected types, as a normal call's generic parameters are, so closures still work.

**Why:** the receiver needs the arguments, and the arguments are normally analysed against the receiver's
candidates. Inferring first and then resolving normally keeps one resolution path.

**How to apply:**
- A solved receiver may name the enclosing function's own generics (`Vec::from(&[x])` in `fun f[U](x: U)`, whose
  body is analysed with `U` open); only one still naming the block's own parameters is skipped (2026-11-24: it used
  `IsConcreteTypeId`, which made every call inside a generic body E72).
- Not reached yet: partly written receivers (`Two[S32]::f`), `ext`-inherited methods (a Todo at
  `InferTemplateReceiver`), and blanket blocks.
- Tests: `TestGenericInference_StaticCall.*`. See [[generic-inference-engine-shape]],
  [[destructure-infers-from-subject]] (the same pick-one-candidate rule).

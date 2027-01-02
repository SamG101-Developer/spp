---
name: void-is-zero-sized
description: Void is a ZST lowering to "{}" (llvm "void" only as a return); by-value Void params stripped, borrows kept; Fun* Args drop Void; comp value Void(); IRBuilder refuses void values
updated: 2027-01-02
---

`Void` is a zero-sized type with one value (std `void.spp`: `!zero_type`). Since 2026-12-13 codegen treats it as one:

- **Lowering.** `Void` is the literal empty struct `{}` (`codegen::VoidStructType`); its one value is the constant
  `{}` (`VoidStructValue`). A `Void` local has a slot, a field is laid out (size 0, every layout, so
  `FieldIndex` never meets a dropped field), `Arr[Void, n]` is `[n x {}]`, a phi or closure environment
  holds `{}`. Only a function's return is llvm `void` (`DeclaredReturnType`, used by function, closure and closure-call
  types); a call to one yields `{}`, and `EmitFnReturn` emits `ret void` whatever value it is given (intrinsics return
  through it too). The C ABI skips `{}` fields when classifying a struct (`CFieldsOf` in `llvm_abi.cpp`), so
  `{S32, Void}` passes as C's `struct {int}`.
- **No value vs Void.** `IsValuelessType` is still "null or llvm `void`": a statement's `nullptr`, never `Void`. A
  block whose final member leaves no value (and did not diverge) yields `{}`, as does a case branch feeding a phi.
- **Catch layer.** `LlvmCtx::Builder` has an `IRBuilderCallbackInserter` (`CheckNoVoidValue`, `llvm_ctx.cpp`): an
  instruction with a `void` operand, a `void` alloca/load/phi/select/GEP, or a `ret` of a type other than its
  function's is an ICE where it is made.
- **Parameters.** One taken by value as `Void` is no parameter: `RemoveVoidParams` strips it (prototypes, each generic
  instance, closures). Borrows are kept: `&Void`, `&mut Void`, and `&self` of `Void` (`IsVoidParam` reads `self`'s own
  `Conv`). The stripped ones stay in the group (`GetDeclaredParams`), so intrinsics read parameters by declared
  position (`fn_impls` uses only the `Declared` accessors), and `CodeGenParams` gives each a slot holding `{}`.
- **Function types.** `FunMov`/`FunMut`/`FunRef` drop by-value `Void` from their `Args` tuple when keyed
  (`WithoutVoidFnArgs`, `Conv == 0`), so `FunMov[(Void,), U]` is `FunMov[(), U]`.
- **Arguments.** `FunctionCallArgumentGroupAst::IsVoidArg` is the one predicate: no convention, not a borrow, type
  `Void`. A `Void` argument landing on a by-value parameter is bound (so `take(nothing())` infers `T = Void`) and the
  slot is dropped (`slot_is_void`), except a borrowed `self`'s slot, read off `slot.Param` because the receiver only
  takes the convention at elaboration. One left with no parameter is unbound but still evaluated (`ElaborateCall`,
  `_ArgValues`). Arguments are paired with the *declared* parameters (`BindSlots`), so a written `Void` one keeps its place; it only
  takes a `Void` argument, and can be left out (`call(5)` for `call(v: Void, a: S32)`).
  Overloads that differ by one only are the same function, so conflict (E23, `fn_signatures::ValueParams`). A candidate taking it beats one leaving it unbound (`MatchRank::Unbound`).
- **Comp time.** A `Void` call's or block's value is `Void()` (an `ObjectInitializerAst`), printed `std::void::Void()`.
  `cmp x: Void = ...` is allowed. E75 (`SppInvalidVoidValueError`) no longer exists.

**Why:** lowering `Void` to llvm `void` made every path that needed an address, a slot or an element crash
(assignment, capture, `&self`, generators, `Vec`, `Arr`, intrinsic parameters read by position), each patched or
rejected one at a time. Triage `../../docs_closed/void-unified-handling.md` (2026-12-12) chose the ZST model.

**How to apply:** a new codegen path handles `Void` like any type; don't add an `IsTypeVoid` or `isVoidTy` guard. A new
call path or callable kind goes through `IsVoidArg`/`RemoveVoidParams`/`_ArgValues`. An intrinsic reads parameters
through `GetDeclaredParams`/`GetDeclaredNonSelfParams`. Tests per path: `test_msc_void_zero_sized.cpp`,
`tests/codegen/check-void.sh`. A stripped parameter in a generic instance has the moved-state trap in
[[spp-generic-sup-cmp-and-void-params]].

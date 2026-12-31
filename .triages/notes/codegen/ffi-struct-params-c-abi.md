---
name: ffi-struct-params-c-abi
description: "!ffi calls take the target's C form, worked out from the whole signature: structs coerced to registers, byval, by pointer or sret; small integers signext/zeroext; transparent classes as their field"
updated: 2026-12-31
---

LLVM passes a value as it is: a struct as its fields, a register each, and an integer with whatever is above it in its
register. C does neither, so `CAbiImpl::SignatureOf` (`../sources/spp/codegen/llvm_abi.cpp`, see
[[abi-conventions-table]]) turns a signature into an `AbiSignature` (`llvm_abi_signature.ixx`), one `AbiPass` a value:
- **Structs** (`PassCStruct`, a `Pass*` function per target family): `Coerce` spills the struct to a slot and loads it
  as a type LLVM puts in the registers C uses; `ByVal` copies it to the stack's argument area; `Indirect` passes a
  pointer to a copy, or for a return, to where the result goes ("sret", ahead of the parameters).
- **The whole signature at once:** on x86-64, RISC-V and LoongArch a struct finding too few registers left takes
  another form, so the rules count registers.
- **`!ffi` is a struct, however many fields it has.** `!ffi(transparent=true)` says a class stands for its one field
  (`Unwrap`; `CRefBytePtr` and `CMutBytePtr` in std): ppc32, s390x, MIPS and others pass the two differently. The
  compiler does not guess from the field count. `NonNull` and `Ptr` are a plain `ptr` already.
- **Integers** (`CExtendOf`, on parameters and the return): every target extends `char`, `short` and `bool`;
  ppc64(le), s390x and sparc64 extend `int` by its signedness, riscv64, loongarch64 and MIPS sign-extend it either
  way. Signedness is the S++ type's own `signed` comp argument (`type_predicates::IsTypeSignedInteger`).
- **One place makes the call** (`EmitAbiCall`): direct calls and a function value's thunk (`BuildFnValue`), which takes
  S++ values like any function value. Attributes go on the call as well as the declaration: `BasicAA` reads `byval`
  from the call alone, and without it DSE deletes the stores filling the copy (open bug 87, 2026-12-26).
- **Refused:** a value C has no type for (`CTypeProblem`, E143: an ordinary class, a variant, an array by itself), and
  a struct on a target with no rule, but for two pointer-sized integers (`CClosure`), passed a register each. That is
  not right everywhere: Hexagon's C puts them in an aligned pair (`r3:2`, skipping `r1`), so it got a rule, `PassHexagon`
  (2026-12-31). Compare `CClosure` with clang before trusting a new target's default.
- **Functions the compiler declares itself** (`getOrInsertFunction`: `sppc_set_args`, `exit`, `sppc_check_failed`) go
  through no `!ffi` declaration and take only scalars, so they need just `AddCExtends`.
- **gcc and clang disagree on MIPS64:** gcc takes a four byte struct argument to be sign-extended, clang does not extend
  it. `PassMips64` does, as gcc builds the C there; without it only `rel` failed.
- A coerced value has no `noundef`: it carries the struct's padding, which nothing wrote.

**Why:** the rules once covered only what sppc needed, and passed the rest as it was: about half of 650 calls were
wrong on every target, with no error (`ffi_abi.py`, 2026-12-26).
**How to apply:** run `tests/codegen/check-ffi-abi.sh` for the target after any change here: it compares what C receives
with what was sent, against the target's own gcc. For a target with no gcc or qemu here, compare with `clang
--target=<t> -S -emit-llvm` on C prototypes. `check-c-abi.sh` checks sppc's declarations in the cross-codegen lane.

---
name: spp-full-width-shift-is-poison
description: "A shift by >= the operand's bit width aborts (ShiftDistance, EmitCheckedShift; E91 at compile time); it once silently did nothing, then was clamped"
updated: 2026-12-03
---

A shift (`<<`, `>>`, `bit_shl`, `bit_shr`, `bit_ashr` and their `_assign`s) by a distance at or past the operand's
width **aborts** at run time: `EmitCheckedShift` (`llvm_fn_impls.cpp`) fails `RuntimeCheck::ShiftDistance` with the
distance and the width. The distance is compared at its own width before it is narrowed, so `1_u8 << 256_u32` does not
wrap into range. A distance type too narrow to reach the width emits no check. At compile time the same shift is E91
(`IsShiftTooWide`). The `_saturating` forms (`EmitSaturatingShift`) answer past the width with the type's bound, and
the `_wrapping` ones in std mask the distance (`& (w - 1_u32)`).

History: `x >>= 32_u32` on a `U32` was a **no-op**: a bare `lshr i32 %x, 32` is poison, and x86 masks a variable
count to its low bits. That made `BigUInt::from` loop forever (`loop temp != zero { ...; temp >>= 32 }`) and OOM the
machine, see [[spp-run-binary-memory-cap]]. On 2026-08-31 `EmitDefinedShift` clamped it instead (0, or all sign bits
for `AShr`, [[signed-shr-is-arithmetic]]); `8d3bcd42` (2026-11-18) replaced the clamp with the check.

Also fixed on 2026-08-31: `SimpleIntrinsicBinopAssign` sized the loaded and stored slot from `that` rather than
`this`, so `&mut U64 >>= U32` loaded and stored 32 bits of a 64-bit slot.

**Why:** a shift past the width has no answer every reader expects (C makes it undefined, Rust panics in debug), so it
is diagnosed like an out-of-range index rather than defined.

**How to apply:** shift by a computed distance only when it is below the width, or use the `_saturating` or
`_wrapping` forms. `check-runtime-checks.sh` has the abort cases (by the width, past it, past the operand's type, a
shift-assign).

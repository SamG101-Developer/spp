---
name: borrows-move-on-use
description: Every borrow (& and &mut) is used up when passed or bound by name; &a / &mut a lends it; TypeRef::IsCopy, not IsMoveOnly
updated: 2026-12-03
---

A borrow, shared or not, moves where it is passed or bound by name (`f(a)`, `let b = a`): it is not `Copy`, whatever it
borrows, and meets no `Copy` bound. `f(&a)` / `f(&mut a)` lends it for the call and keeps `a`. Before 2026-11-30 a
borrow copied or moved by what it pointed at, so `read(s); read(s)` with `s: &Str` was E5 while `let a = n; let b = n`
with `n: &mut S32` made two live `&mut`s.

`TypeRef::IsCopy()` answers "does a use by name copy" (false for any borrow); `IsMoveOnly()` still means "owned and not
Copy" (what is dropped), and borrows are not that. Two uses are not moves of the borrow: a by-value `self` receiver
reached through a borrow of a `Copy` type copies the value behind it (`x.add_wrapping(1)` with `x: &mut U64`); and a
narrowed view that is itself a borrow ("is &T(..)" on `&T or None`, the iterable loop's lowering) moves the borrow out
of its owner, which is borrowed memory only if the owner is.

**Why:** chosen over "& is Copy" for one rule ("a borrow is used up by name; write & to keep it") and because loans then
always transfer on a by-name use, never needing to be shared with a copy.

**How to apply:** pass `&a` / `&mut a` when `a` is used again after; a yielded `&T or None` is matched once (bind it,
then `case r of`). A new site deciding copy-or-move asks `TypeRef::IsCopy`. Not the debugger: it describes a binding as ending
at its move only if `IsMoveOnly` (`codegen::DeclareVariable`), because reading through a borrow (`p.y`) loads it as a
move does, and a borrow passed on still points at live memory. With `not IsCopy()` there, every `&` parameter read
"optimized out" after its first use in dev (2026-11-30 to 2026-12-03, `check-debug-info`).

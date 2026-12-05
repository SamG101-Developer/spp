---
name: spp-test-writing-idioms
description: "Syntax that costs a rebuild each time it is guessed wrong when writing s++ tests or benchmarks"
updated: 2026-12-01
---

Collected while writing std unit tests — each of these was found by a failed build, so check here first.

- **Case patterns are destructure-only.** There is no bare `is T { .. }` and no `is T as n { .. }`. Matching an alternative of a variant is `is S32() { .. }` — the object-destructure form with an empty list. A class *with* attributes must list them or use the skip form: `is Vec[S32](..) { .. }`, else E47 "Argument Missing".
- **The subject is flow-narrowed inside the branch**, so use the subject's own name (`v`) to read the narrowed value; there is no binding to introduce.
- A nested `case ... of { .. }` **on one line** inside another branch is a syntax error. Split it into two statements.
- **Unary minus only applies to literals.** `-x` on a variable is a syntax error; write `0_s32 - x`.
- **Comparison-branch values are comma-separated:** `== b'\n', b'\r' { .. }`. `a | b` there is a *bitwise or* (it silently compared against 0x0f in `BufRead::read_line` and never stripped a line ending).
- `of` is a **keyword** — it cannot be a function name.
- **Nothing has to be consumed** (affine since 2026-11-23, [[affine-ownership]]): a test binding a non-`Copy` value needs no `drop(x)`; it is dropped at its scope's end. Only a `!must_use` value (a `Res`, a `Fut`) left as a statement is an error (E95).
- **`Vec` and `drop` are in scope unqualified** in std test modules; everything else needs its full path, and the path mirrors directories *plus filename* — `src/std/rc/rc.spp` is `std::rc::rc::Rc`, not `std::rc::Rc`.
- **Keywords that bite as identifiers:** `of` and `ext` cannot be variable or function names.
- **No escape sequences in string literals** — `\"` is a syntax error.
- **Deref is postfix `@`** (`x@`, `v[i]@`); there is no prefix `*`. A `Vec` from values is `Vec::from(&[1, 2, 3])` (a
  borrowed array literal; `Vec::from([..])` is E51), else `Vec[T]()` then `append`, not `push`.
- `RawBuf` indexes to `&T or None`, not a plain borrow, so `buf[i]@` does not compile; use `take_at`.
- **`unwrap_or` evaluates its fallback eagerly** — it is an ordinary argument. Use **`unwrap_or_else`** with a closure when the fallback is expensive or can fault. A real bug came from this: `TimePoint::duration_since` fell back on an expression that underflowed and aborted in exactly the case where the fallback was not needed.
- Test groups: `!test(group="std/x/y")` in `tst/std/x/y.spp`. `spp test` takes **at most one** `-g`.

Found writing the run-time benchmarks (`benchmarks/runtime`, 2026-11-02), for a project rather than the std:

- **`Vec` is in the prelude for a project too**: `use std::vector::Vec` is E14 (duplicate). `Range` and `Copy` are not.
- **The array type is `std::array::Arr[T, n_uz]`**; `[T; n]` is only the literal (`[0_s64; 16_uz]`), and as a type it
  is a syntax error.
- **A closure capturing by value (`caps k`) can be called once**: the second call is "uninitialized memory used". Capture
  by borrow (`caps &k`, read `k@`) to call it in a loop.
- **Passing a `&mut` parameter on to a call uses it up**: a second call with it is "uninitialized memory used". Pass it
  to one callee, or have the owner make each borrow (`f(&mut v)` twice).
- **Print with the formatted `println`** (std `3af56ae`, 2026-11-03): `use std::console::println`, then
  `println("{}\n{}", a, b)`, as the Rust versions do. The old per-type `show`/`show_s` helpers are gone (a generic
  `show[T]` could not call `Str::from(x)`: no `From` impl is chosen for an unbound `T`).
- **There is no integer parsing of arguments**; `std::os::env::get_env` and `args` return unparsed `OsStr`s (`to_str()`
  / `to_str_lossy()` for text). For an input the optimiser must not see, use `std::hints::black_box` (`use
  std::hints::black_box`), as Rust's `black_box`. It replaced each benchmark's `hide()` (a volatile round-trip).
- **Methods in a `sup` block are private by default**: mark each one called from outside `!public`. An override in
  `sup X ext Base` must not be: it takes the base method's visibility, and `!public` on it is "invalid target of
  annotation".
- **`None` is a zero type**: `ret None`, not `ret None()`. `Some(val=x)`, `Pass(val=x)`, `Fail(err=x)`; match with
  `is Some[U64](val)`, `is Pass[U64](val)`.
- **Dynamic dispatch is `dyn`** (since 2026-11-30): a `!virtual_method` on the base, overrides in `sup X ext Base`, and
  values behind `&dyn Base` or `Single[dyn Base]` (`benchmarks/runtime/codegen/dyn_dispatch`). For an indirect call
  that is not a method, use a function value (`FunRef[(U64,), U64]`) passed to a `!no_inline` function.
- `v[mut i]@ = x` writes an element; `v[i]@` reads one. `F64::from(u)`, `S64::from(f)` (truncating) and
  `USize::from(u64)` convert.

Found writing the differential programs (`tests/differential`, 2026-11-13):

- **`caps` is a keyword** (closure captures): not a variable name.
- **Logical not is postfix `.not` with no brackets** (`c.not`); prefix `not c` and `c.not()` are errors (`bit_not()` is
  the bitwise method). **Float literals have no exponent**: spell `1.0e-310` out in full.
- **A `&` parameter passed on is used up too**, like a `&mut` one: recursing twice with `v` is "uninitialized memory
  used". Reborrow at each call: `f(&v, ..)`.
- **`let r = &x` is a syntax error**: borrows are made at a call's arguments only.
- **A shift distance is always `U32`**, for signed and unsigned operands alike.
- **A class of `Copy` fields still moves** until `sup C ext std::copy::Copy { }`, and then cannot superimpose `Drop` (E131).
- **`v[i]` of a `Vec[Str]` is already a borrow**: pass `words[k]` to a `&StrView` parameter; `&words[k]@` is E70.

**C++ unit tests that lex:** call `lexer.Lex()` before `lexer.PreludeTokenIndex()`, in separate statements, never
both as arguments of one call (`ForFile(lexer.Lex(), path, lexer.PreludeTokenIndex())`): C++ does not fix the order
arguments are evaluated in, and GCC reads the index first, before lexing has set it, so the prelude reads as the
author's code (2026-11-11, `test_msc_source_positions.cpp`, `test_msc_error_files.cpp`).

Related: [[affine-ownership]], [[build-workflow]], [[add-tests-even-if-failing]].

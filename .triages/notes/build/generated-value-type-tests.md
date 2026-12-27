---
name: generated-value-type-tests
description: "tests/codegen/value_types.py writes a compile-time value every way, in every place a type goes, used every way; each must do what the plain literal does; open bugs are listed in KNOWN"
updated: 2026-12-27
---

`tests/codegen/check-value-types.sh` builds the programs of `value_types.py`: `VALUES` (a literal, a call, a class's
constant, a tuple of a call, ...) x `PLACES` (a parameter, an alias, `Opt`, a `sup` header, ...) x `USES` (an attribute, a
method, inference, ...), 1,424 cases. Nothing expected is written by hand: a case is compared with the `literal` one of the
same place and use, printed value or error code.

- Every case has classes of its own. With shared ones, another case spelling the literal would make the instance, and
  hide a fault.
- Cases that work share programs of 60. If one fails to build, each of its cases is built alone, to name the bad ones.
- A program to be refused is one of its own.
- `KNOWN` lists what open bugs fail. The known failures of one bug and place share a program, so the check only notices a
  fix (`FIXED`, which fails it) once all of them work. After a partial fix, emit the cases one by one and narrow the
  entry in the same commit.
- To look at one case: `value_types.py emit <dir> <case number>`. The numbers change when a value, place or use is added.

**Why:** the hand-written tests each had one spelling in one place, and none called a method on such a type, so bugs 105
to 110 (a type made before its value can be read, [[types-held-back-until-read]]) went unseen while 73 to 76, 78 and 104
were fixed singly.

**How to apply:** a new kind of compile-time value gets a line in `VALUES`, and a new place a type can be written gets a
`place_*`. Related: [[comp-key-structural-parts]], [[generated-ownership-tests]].

#!/usr/bin/env python3
"""The cases of check-abi-layouts.sh: classes laid out by every convention, used in every way a layout matters to.

Each case is one class: its convention ("ABIS"), its fields ("SHAPES") and what sort of class it is ("KINDS"), put
through one use ("op_*"). Every convention meets every kind in every use, and every pair of choices meets somewhere. No
expected output is written by hand. The generator knows the value of each field and what the use does to it, and works
out sizes from each convention's rule by itself, never from the compiler. The judge asks of every case that:

  - each field reads as it was written, and a guard beside the value's storage is as it was;
  - "size_of" and "align_of" are what the convention's rule gives;
  - each owned field is dropped once, after it was made, and is alive whenever it is read.

  abi_layouts.py emit <out-dir> [case ...]   write the programs and their manifest (only the cases named, one each)
  abi_layouts.py split <out-dir>             write each case of a program that failed as a program of its own
  abi_layouts.py judge <out-dir>             read each program's build and run
"""

from __future__ import annotations

import itertools
import json
import re
import sys
from collections import Counter
from collections.abc import Callable
from dataclasses import dataclass, field
from pathlib import Path

PER_PROGRAM = 60
COMPILER_ABIS = Path(__file__).resolve().parents[2] / "sources" / "spp" / "codegen" / "llvm_abi.cpp"

PRELUDE = """\
use std::console::println
use std::hints::black_box
use std::mem::ops::align_of
use std::mem::ops::size_of

!conv("C")
cls Noisy { !public n: U32 }
sup Noisy ext std::ops::drop::Drop { fun drop(self) -> Void { println("drop {}", self.n) } }
fun make(n: U32) -> Noisy {
    println("make {}", n)
    ret Noisy(n=n)
}

cls Spp { !public a: U8
    !public b: U64
    !public c: U8 }
sup Spp ext Copy { }

!ffi
cls Ffi { !public a: U8
    !public b: U64
    !public c: U8 }
sup Ffi ext Copy { }

!ffi(transparent=true)
cls Thin { !public a: U32 }
sup Thin ext Copy { }

!conv("C")
cls Guard[T] { !public lo: U64
    !public v: T
    !public hi: U64 }

fun sevens() -> Vec[U64] {
    let mut out = Vec[U64]::new_with_capacity(4_uz)
    let mut i = 0_uz
    loop i < 4_uz {
        out.append(7_u64)
        i += 1_uz
    }
    ret out
}
fun total(of_all: &Vec[U64]) -> U64 {
    let mut sum = 0_u64
    let mut i = 0_uz
    loop i < 4_uz {
        sum += of_all[i]@
        i += 1_uz
    }
    ret sum
}
"""

# -- Types ------------------------------------------------------------------------------------------------------------

# A number, by its size, which is its alignment too.
NUMBERS = {"U8": 1, "U16": 2, "U32": 4, "U64": 8, "U128": 16, "F32": 4, "F64": 8, "Bool": 1}


@dataclass(frozen=True)
class Array:
    item: Type
    count: int


@dataclass(frozen=True)
class Tuple:
    items: tuple[Type, ...]


@dataclass(frozen=True)
class Class:
    """A class of the prelude, by the convention it is laid out by."""

    name: str
    abi: str
    fields: tuple[tuple[str, Type], ...]


Type = str | Array | Tuple | Class

NOISY = Class("Noisy", "C", (("n", "U32"),))
SPP = Class("Spp", "spp", (("a", "U8"), ("b", "U64"), ("c", "U8")))
FFI = Class("Ffi", "C", SPP.fields)
THIN = Class("Thin", "C", (("a", "U32"),))


def name_of(ty: Type) -> str:
    match ty:
        case Array(item, count):
            return f"[{name_of(item)}; {count}_uz]"
        case Tuple(items):
            return f"({', '.join(map(name_of, items))})"
        case Class(name):
            return name
    return ty


def owns(ty: Type) -> bool:
    match ty:
        case Array(item):
            return owns(item)
        case Tuple(items):
            return any(map(owns, items))
    return ty is NOISY


def round_up(size: int, align: int) -> int:
    return -(-size // align) * align


def laid_out(abi: str, parts: list[tuple[int, int]]) -> tuple[int, int]:
    """The size and alignment "abi" gives a class of "parts", each a size and alignment."""
    match abi:
        case "spp":
            parts = sorted(parts, key=lambda part: (-part[1], -part[0]))
        case "C":
            pass
        case _:
            raise ValueError(f"no layout rule for {abi}")
    size, widest = 0, 1
    for part, align in parts:
        size = round_up(size, align) + part
        widest = max(widest, align)
    return round_up(size, widest), widest


def measure(ty: Type) -> tuple[int, int]:
    match ty:
        case Array(item, count):
            size, align = measure(item)
            return size * count, align
        case Tuple(items):
            return laid_out("C", [measure(item) for item in items])
        case Class(_, abi, fields):
            return laid_out(abi, [measure(part) for _, part in fields])
        case "Void":
            return 0, 1
    return NUMBERS[ty], NUMBERS[ty]


# -- Values -----------------------------------------------------------------------------------------------------------


class Numbers:
    """A different number for each field of a value, by the value's "seed"."""

    def __init__(self, seed: int) -> None:
        self.next = 3 + 37 * seed

    def take(self) -> int:
        self.next += 2
        return self.next


@dataclass
class Value:
    """A value written out: what making it logs, and each number in it, by how it is reached."""

    text: str
    made: list[str] = field(default_factory=list)
    reads: list[tuple[str, str, bool]] = field(default_factory=list)

    def under(self, step: str) -> list[tuple[str, str, bool]]:
        return [(step + path, shown, owned) for path, shown, owned in self.reads]


def value(ty: Type, numbers: Numbers) -> Value:
    def joined(steps: list[str], parts: list[Value], text: str) -> Value:
        return Value(
            text,
            [line for part in parts for line in part.made],
            [read for step, part in zip(steps, parts, strict=True) for read in part.under(step)],
        )

    match ty:
        case Array(item, count):
            parts = [value(item, numbers) for _ in range(count)]
            return joined([f"[{i}_uz]" for i in range(count)], parts, f"[{', '.join(p.text for p in parts)}]")
        case Tuple(items):
            parts = [value(item, numbers) for item in items]
            return joined([f".{i}" for i in range(len(items))], parts, f"({', '.join(p.text for p in parts)})")
        case Class("Noisy"):
            n = numbers.take()
            return Value(f"make({n}_u32)", [f"make {n}"], [(".n", str(n), True)])
        case Class(name, _, fields):
            parts = [value(part, numbers) for _, part in fields]
            named = ", ".join(f"{key}={part.text}" for (key, _), part in zip(fields, parts, strict=True))
            return joined([f".{key}" for key, _ in fields], parts, f"{name}({named})")
        case "Void":
            return Value("")
    n = numbers.take()
    match ty:
        case "Bool":
            shown = text = "true" if n % 2 == 1 else "false"
        case "F32" | "F64":
            text, shown = f"{n}.5_{ty.lower()}", f"{n}.500000"
        case _:
            # Every byte of a wide one holds something, so that one cut short shows.
            wide = n * (sum(1 << 8 * i for i in range(NUMBERS[ty])) if ty != "U8" else 1)
            text, shown = f"{wide}_{ty.lower()}", str(wide)
    return Value(text, [], [("", shown, False)])


# -- Choices ----------------------------------------------------------------------------------------------------------

# What a class is written as, and the convention that gives it.
ABIS = {
    "default": ("", "spp"),
    "conv_spp": ('!conv("spp")\n', "spp"),
    "conv_c": ('!conv("C")\n', "C"),
    "ffi": ("!ffi\n", "C"),
    "transparent": ("!ffi(transparent=true)\n", "C"),
    "tuple": ("", "C"),
}
FFI_ABIS = {"ffi", "transparent"}

SHAPES: dict[str, list[Type]] = {
    "padded": ["U8", "U64", "U8"],
    "widest_first": ["U64", "U32", "U16", "U8"],
    "small": ["U8", "U16", "U8"],
    "floats": ["Bool", "F64", "F32"],
    "extended": ["U8", "U128", "U16"],
    "void_between": ["U8", "Void", "U64"],
    "void_last": ["U16", "U8", "Void"],
    "array": ["U8", Array("U16", 3), "U32"],
    "array_of_classes": ["U8", Array(FFI, 2), "U8"],
    "holds_tuple": ["U8", Tuple(("U8", "U32")), "U8"],
    "holds_spp": ["U8", SPP, "U8"],
    "holds_ffi": ["U8", FFI, "U32"],
    "holds_transparent": ["U8", THIN, "U8"],
    "owned": ["U8", NOISY, "U64", NOISY],
    "owned_array": ["U8", Array(NOISY, 2), "U64"],
    "one": ["U64"],
    "one_bool": ["Bool"],
    "one_float": ["F64"],
    "one_transparent": [THIN],
    "one_owned": [NOISY],
}

# The pointers a superimposed type puts ahead of a class's own fields.
KINDS = {"plain": 0, "generic": 0, "comp_generic": 0, "inherits": 0, "gen": 1, "fun": 2}


@dataclass
class Case:
    number: int
    abi: str
    shape: str
    kind: str
    op: str
    fields: list[tuple[str, Type]] = field(init=False)

    def __post_init__(self) -> None:
        parts = list(SHAPES[self.shape])
        if self.kind == "comp_generic" and self.abi != "transparent":
            parts.append(Array("U8", 3))
        keys = range(len(parts)) if self.abi == "tuple" else (f"f{i}" for i in range(len(parts)))
        self.fields = [(str(key), part) for key, part in zip(keys, parts, strict=True)]

    @property
    def name(self) -> str:
        return f"{self.abi}, {self.shape}, {self.kind}, {self.op}"

    @property
    def type(self) -> str:
        n, parts = self.number, [part for _, part in self.fields]
        if self.abi == "tuple":
            return f"({', '.join(map(name_of, parts))}{',' if len(parts) == 1 else ''})"
        return f"C{n}" + {"generic": f"[{name_of(parts[0])}]", "comp_generic": "[3_uz]"}.get(self.kind, "")

    @property
    def owns(self) -> bool:
        return any(owns(part) for _, part in self.fields)

    @property
    def holds_void(self) -> bool:
        return any(part == "Void" for _, part in self.fields)

    def measured(self) -> tuple[int, int]:
        pointer = measure("U64")
        own = self.fields
        if self.kind == "inherits":
            # A class's own fields go ahead of those it inherits.
            half = len(own) // 2
            own = own[half:] + own[:half]
        return laid_out(ABIS[self.abi][1], [pointer] * KINDS[self.kind] + [measure(part) for _, part in own])

    def parts(self, seed: int) -> list[tuple[str, Type, Value]]:
        numbers = Numbers(seed)
        return [(key, part, value(part, numbers)) for key, part in self.fields]

    def literal(self, seed: int) -> str:
        parts = self.parts(seed)
        if self.abi == "tuple":
            return f"({', '.join(v.text for _, _, v in parts)}{',' if len(parts) == 1 else ''})"
        return f"{self.type}({', '.join(f'{key}={v.text}' for key, part, v in parts if part != 'Void')})"


@dataclass
class Code:
    """What a use adds: declarations, statements, and the lines they log."""

    top: list[str] = field(default_factory=list)
    body: list[str] = field(default_factory=list)
    want: list[str] = field(default_factory=list)


def shown(key: str, v: Value) -> list[str]:
    """What reading every number of field "key" logs: an owned one as held, so that it is alive is checked."""
    return [f"{'held' if owned else key} {number}" for _, number, owned in v.reads]


def read(key: str, v: Value, expr: str) -> list[str]:
    """Statements reading every number of field "key", which "expr" reaches."""
    return [
        f'println("{"held" if owned else key} {{}}", {expr}{path}{"@" if path.endswith("]") else ""})'
        for path, _, owned in v.reads
    ]


def seen(c: Case, *seeds: int) -> list[str]:
    return [line for seed in seeds for key, _, v in c.parts(seed) for line in shown(key, v)]


def made(c: Case, *seeds: int) -> list[str]:
    return [line for seed in seeds for _, _, v in c.parts(seed) for line in v.made]


# -- Uses -------------------------------------------------------------------------------------------------------------
# "one()" and "two()" make the values of seeds 1 and 2, and "see" reads one through a borrow.


def op_size(c: Case) -> Code:
    size, align = c.measured()
    return Code(
        [f"cmp size{c.number}: USize = size_of[{c.type}]()", f"cmp align{c.number}: USize = align_of[{c.type}]()"],
        [
            f'println("size {{}} {{}}", size_of[{c.type}](), align_of[{c.type}]())',
            f'println("size {{}} {{}}", size{c.number}, align{c.number})',
            f'println("size {{}}", size_of[[{c.type}; 3_uz]]())',
        ],
        [f"size {size} {align}"] * 2 + [f"size {size * 3}"],
    )


def op_read(c: Case) -> Code:
    body = ["let x = one()", "see(&x)"]
    for key, _, v in c.parts(1):
        body += read(key, v, f"x.{key}")
    return Code([], body, made(c, 1) + seen(c, 1, 1))


def op_write(c: Case) -> Code:
    """Each field written alone, and every field read after: a write too wide shows in its neighbour."""
    out = Code([], ["let mut x = one()"], made(c, 1))
    now = c.parts(1)
    for i, (key, part, v) in reversed(list(enumerate(c.parts(2)))):
        if part == "Void":
            continue
        out.body += [f"x.{key} = {v.text}", "see(&x)"]
        now[i] = (key, part, v)
        out.want += v.made + [line for k, _, held in now for line in shown(k, held)]
    return out


def op_borrow(c: Case) -> Code:
    out = Code([], ["let mut x = one()"], made(c, 1))
    now = c.parts(1)
    for i, (key, part, v) in enumerate(c.parts(2)):
        if part == "Void":
            continue
        ty, n = name_of(part), f"{c.number}_{i}"
        out.top += [
            f"fun get{n}(v: &{ty}) -> Void {{",
            *(read(key, v, "v") if v.reads[0][0] else [f'println("{key} {{}}", v@)']),
            "}",
            f"fun set{n}(v: &mut {ty}) -> Void {{ v@ = {v.text} }}",
        ]
        out.body += [f"get{n}(&x.{key})", f"set{n}(&mut x.{key})", "see(&x)"]
        out.want += shown(key, now[i][2]) + v.made
        now[i] = (key, part, v)
        out.want += [line for k, _, held in now for line in shown(k, held)]
    return out


def bound(c: Case) -> tuple[str, list[str]]:
    """A pattern naming every field, and the statements reading them."""
    names = [f"f{i}" for i in range(len(c.fields))]
    if c.abi == "tuple":
        # A pattern of one takes no comma after it, as its value does.
        pattern = f"({', '.join(names)})"
    else:
        listed = [key for key, part in c.fields if part != "Void"] + ([".."] if c.holds_void else [])
        pattern = f"{c.type}({', '.join(listed)})"
    reads = [line for name, (key, _, v) in zip(names, c.parts(1), strict=True) for line in read(key, v, name)]
    return pattern, reads


def op_destructure(c: Case) -> Code:
    pattern, reads = bound(c)
    return Code([], [f"let {pattern} = one()", *reads], made(c, 1) + seen(c, 1))


def op_match(c: Case) -> Code:
    pattern, reads = bound(c)
    # No pattern matches a tuple a variant holds (E33), so one is matched as itself.
    held, rest = f"{c.type} or U8", ['else { println("another member") }']
    if c.abi == "tuple":
        held, rest = c.type, []
    body = [f"let x: {held} = one()", "case x of {", f"is {pattern} {{", *reads, "}", *rest, "}"]
    return Code([], body, made(c, 1) + seen(c, 1))


def op_pass(c: Case) -> Code:
    top = [
        "!std::llvm::no_inline",
        f"fun pass{c.number}(a: U8, v: {c.type}, b: U64) -> {c.type} {{",
        'println("beside {} {}", a, b)',
        f"see{c.number}(&v)",
        "ret v",
        "}",
    ]
    body = [f"let x = pass{c.number}(5_u8, one(), 6_u64)", "see(&x)"]
    return Code(top, body, [*made(c, 1), "beside 5 6", *seen(c, 1, 1)])


def op_function_value(c: Case) -> Code:
    top = [
        f"fun same{c.number}(v: {c.type}) -> {c.type} {{ ret v }}",
        "!std::llvm::no_inline",
        f"fun through{c.number}(f: FunRef[({c.type},), {c.type}], v: {c.type}) -> {c.type} {{ ret f(v) }}",
    ]
    return Code(top, [f"let x = through{c.number}(same{c.number}, one())", "see(&x)"], made(c, 1) + seen(c, 1))


def op_closure(c: Case) -> Code:
    body = ["let x = one()", f"let held = |a: U8 caps x| -> Void {{ see{c.number}(&x) }}", "held(1_u8)"]
    return Code([], body, made(c, 1) + seen(c, 1))


def op_generator(c: Case) -> Code:
    """Held in a coroutine's frame over a yield, then yielded."""
    top = [
        f"cor give{c.number}(v: {c.type}) -> Gen[{c.type}] {{",
        f"let w = two{c.number}()",
        f"gen one{c.number}()",
        f"see{c.number}(&v)",
        f"see{c.number}(&w)",
        "gen v",
        "}",
    ]
    body = [f"loop x in give{c.number}(one()) {{ see(&x) }}"]
    return Code(top, body, made(c, 1, 2, 1) + seen(c, 1, 1, 2, 1))


def op_call(c: Case) -> Code:
    return Code([], ["let x = one()", "x(9_s32)"], [*made(c, 1), "called 9", *seen(c, 1)])


GUARDED = ["let lo = sevens()", "let hi = sevens()", 'println("guard {} {}", total(&lo), total(&hi))']


def op_vec(c: Case) -> Code:
    body = [
        GUARDED[0],
        f"let mut xs = Vec[{c.type}]::new_with_capacity(3_uz)",
        GUARDED[1],
        *(f"xs.append({call})" for call in ("one()", "two()", "one()")),
        GUARDED[2],
        *(f"see(xs[{i}_uz])" for i in range(3)),
        "loop x in xs.iter_mov() { see(&x) }",
    ]
    return Code([], body, [*made(c, 1, 2, 1), "guard 28 28", *seen(c, 1, 2, 1) * 2])


def op_vec_grows(c: Case) -> Code:
    body = [
        f"let mut xs = Vec[{c.type}]::new()",
        "let mut i = 0_uz",
        "loop i < 5_uz {",
        "xs.append(one())",
        "xs.append(two())",
        "i += 1_uz",
        "}",
        "see(xs[0_uz])",
        "see(xs[9_uz])",
    ]
    return Code([], body, made(c, *(1, 2) * 5) + seen(c, 1, 2))


def op_single(c: Case) -> Code:
    body = [
        GUARDED[0],
        f"let x = std::single::Single[{c.type}]::new(one())",
        *GUARDED[1:],
        "let y = x.read()",
        "see(&y)",
    ]
    return Code([], body, [*made(c, 1), "guard 28 28", *seen(c, 1)])


def op_array(c: Case) -> Code:
    literal = f"Guard[[{c.type}; 3_uz]](lo=7_u64, v=[one(), two(), one()], hi=8_u64)"
    body = [
        f"let mut g = {literal}",
        "g.v = [two(), one(), one()]",
        'println("guard {} {}", g.lo, g.hi)',
        *(f"see(&g.v[{i}_uz])" for i in range(3)),
    ]
    return Code([], body, [*made(c, 1, 2, 1, 2, 1, 1), "guard 7 8", *seen(c, 2, 1, 1)])


def op_guarded(c: Case) -> Code:
    body = [
        f"let mut g = Guard[{c.type}](lo=7_u64, v=one(), hi=8_u64)",
        "see(&g.v)",
        "g.v = two()",
        'println("guard {} {}", g.lo, g.hi)',
        "see(&g.v)",
    ]
    return Code([], body, [*made(c, 1), *seen(c, 1), *made(c, 2), "guard 7 8", *seen(c, 2)])


def op_variant(c: Case) -> Code:
    body = [
        f"let mut g = Guard[{c.type} or U8](lo=7_u64, v=5_u8, hi=8_u64)",
        "g.v = two()",
        'println("guard {} {}", g.lo, g.hi)',
        "let v = g.v",
        f"case v of {{ is {c.type}(..) {{ see(&v) }}",
        'else { println("another member") } }',
    ]
    return Code([], body, [*made(c, 2), "guard 7 8", *seen(c, 2)])


def op_tuple_element(c: Case) -> Code:
    body = ["let t = (5_u8, one(), 6_u64)", 'println("beside {} {}", t.0, t.2)', "see(&t.1)"]
    return Code([], body, [*made(c, 1), "beside 5 6", *seen(c, 1)])


def op_copy(c: Case) -> Code:
    key, _, v = next(part for part in c.parts(2) if part[1] != "Void")
    changed = [line for k, _, held in c.parts(1) for line in shown(k, v if k == key else held)]
    body = ["let x = one()", "let mut y = x", f"y.{key} = {v.text}", "see(&x)", "see(&y)"]
    return Code([], body, seen(c, 1) + changed)


def op_assign(c: Case) -> Code:
    body = ["let mut x = one()", "x = two()", "see(&x)", "let y = x", "see(&y)"]
    return Code([], body, made(c, 1, 2) + seen(c, 2, 2))


def op_swap(c: Case) -> Code:
    body = [
        "let mut x = one()",
        "let mut y = two()",
        "std::mem::ops::swap(&mut x, &mut y)",
        "see(&x)",
        "let z = std::mem::ops::replace(&mut x, one())",
        "see(&x)",
        "see(&y)",
        "see(&z)",
    ]
    return Code([], body, made(c, 1, 2) + seen(c, 2) + made(c, 1) + seen(c, 1, 1, 2))


def op_constant(c: Case) -> Code:
    top = [f"cmp k{c.number}: {c.type} = {c.literal(1)}"]
    return Code(top, [f"see(&k{c.number})", f"let x = k{c.number}", "see(&x)"], seen(c, 1, 1))


def op_drop(c: Case) -> Code:
    body = ["let x = one()", "std::mem::ops::drop(x)", 'println("gone")']
    return Code([], body, [*made(c, 1), "gone"])


def op_take_field(c: Case) -> Code:
    """One field moved out, the widest-aligned or the first owned, and the rest read where they are."""
    parts = [part for part in c.parts(1) if part[1] != "Void"]
    taken = next((part for part in parts if owns(part[1])), max(parts, key=lambda part: measure(part[1])[1]))
    out = Code([], ["let x = one()", f"let y = x.{taken[0]}"], made(c, 1))
    for key, _, v in [taken] + [part for part in parts if part[0] != taken[0]]:
        out.body += read(key, v, "y" if key == taken[0] else f"x.{key}")
        out.want += shown(key, v)
    return out


OPS: dict[str, Callable[[Case], Code]] = {
    name.removeprefix("op_"): op for name, op in list(globals().items()) if name.startswith("op_")
}


# -- Cases ------------------------------------------------------------------------------------------------------------


def allowed(abi: str, shape: str, kind: str, op: str) -> bool:
    """Whether the language has such a class, and such a use of it."""
    parts = SHAPES[shape]
    if abi == "tuple" and (kind != "plain" or "Void" in parts):
        return False
    if abi == "transparent" and (len(parts) != 1 or NOISY in parts):
        return False
    if abi in FFI_ABIS and SPP in parts:
        return False
    if abi == "tuple" and op == "variant":
        return False
    if kind == "inherits" and len(parts) < 2:
        return False
    # A value of a generator class is only ever made by a coroutine (E44).
    if (kind == "gen" and op != "size") or (op == "call" and kind != "fun"):
        return False
    return not (op in {"copy", "constant"} and any(map(owns, parts)))


@dataclass(frozen=True)
class Known:
    """Cases an open bug (.triages/open-bugs.md, by number, or what else tells of it) fails: those of these choices, any if one is left out."""

    bug: str
    abis: tuple[str, ...] = tuple(ABIS)
    shapes: tuple[str, ...] = tuple(SHAPES)
    kinds: tuple[str, ...] = tuple(KINDS)
    ops: tuple[str, ...] = tuple(OPS)


# The first that covers a case is its bug. One that now does what it should fails the check, so an entry goes with the
# fix.
OWNED = tuple(shape for shape, parts in SHAPES.items() if any(map(owns, parts)))
KNOWN = [
    # A class extending a "Fun*" type is called and dropped as a closure, through pointers nothing sets
    # (.triages/notes/language/user-callables-extend-closure-types.md).
    Known("user callables", kinds=("fun",), ops=("call",)),
    Known("user callables", shapes=OWNED, kinds=("fun",), ops=tuple(OPS.keys() - {"size", "take_field"})),
    # Right with its only owned field taken, as nothing is then left to drop.
    Known("user callables", shapes=("owned",), kinds=("fun",), ops=("take_field",)),
]


def known_bug(abi: str, shape: str, kind: str, op: str) -> str | None:
    return next((k.bug for k in KNOWN if abi in k.abis and shape in k.shapes and kind in k.kinds and op in k.ops), None)


def bug_of(c: Case) -> str | None:
    return known_bug(c.abi, c.shape, c.kind, c.op)


def all_cases() -> list[Case]:
    """Every convention, kind and use together, each with the shape that meets most of what its shape has not met yet;
    then whatever pair with a shape is left. A known failure is chosen only where nothing else will do."""
    every = [choice for choice in itertools.product(ABIS, SHAPES, KINDS, OPS) if allowed(*choice)]

    def pairs(choice: tuple[str, ...]) -> set[tuple[int, str, str]]:
        return {(i, choice[1], choice[i]) for i in (0, 2, 3)}

    left = set().union(*map(pairs, every))
    chosen = []
    by_rest: dict[tuple[str, ...], list[tuple[str, ...]]] = {}
    for choice in every:
        by_rest.setdefault((choice[0], *choice[2:]), []).append(choice)
    used: Counter[str] = Counter()
    for choices in by_rest.values():
        best = max(choices, key=lambda choice: (not known_bug(*choice), len(pairs(choice) & left), -used[choice[1]]))
        used[best[1]] += 1
        left -= pairs(best)
        chosen.append(best)
    while left:
        best = max(every, key=lambda choice: len(pairs(choice) & left))
        left -= pairs(best)
        chosen.append(best)
    return [Case(number, *choice) for number, choice in enumerate(chosen)]


def check_abis() -> None:
    """Every convention the compiler has is one of "ABIS"."""
    names = set(re.findall(r'auto Name\(\) const -> StrView override \{ return "(\w+)"; \}', COMPILER_ABIS.read_text()))
    if names != {rule for _, rule in ABIS.values()}:
        sys.exit(f"the compiler's conventions are {sorted(names)}: give each an entry in ABIS, and a rule in laid_out")


# -- Writing ----------------------------------------------------------------------------------------------------------


def declared(c: Case) -> list[str]:
    """The class itself."""
    if c.abi == "tuple":
        return []
    n, attribute = c.number, ABIS[c.abi][0]
    head, params, name = f"C{n}", "", f"C{n}"
    fields = [(key, name_of(part)) for key, part in c.fields]
    if c.kind == "generic":
        head, params, name = f"C{n}[T]", "[T] ", f"C{n}[T]"
        fields[0] = (fields[0][0], "T")
    if c.kind == "comp_generic":
        head, params, name = f"C{n}[cmp n: USize]", "[cmp n: USize] ", f"C{n}[n]"
        if c.abi != "transparent":
            fields[-1] = (fields[-1][0], "[U8; n]")

    def cls(title: str, own: list[tuple[str, str]]) -> str:
        return f"{attribute}cls {title} {{\n" + "".join(f"!public {key}: {ty}\n" for key, ty in own) + "}"

    out, copied = [], [(params, name)]
    if c.kind == "inherits":
        half = len(fields) // 2
        out += [cls(f"B{n}", fields[:half]), cls(head, fields[half:]), f"sup C{n} ext B{n} {{ }}"]
        copied.append(("", f"B{n}"))
    else:
        out.append(cls(head, fields))
    if c.kind == "gen":
        out.append(f"sup C{n} ext Gen[S32] {{ }}")
    if c.kind == "fun":
        call = f'fun call_mov(self, args: (S32,)) -> Void {{ println("called {{}}", args.0)\nsee{n}(&self) }}'
        out.append(f"sup C{n} ext FunMov[(S32,), Void] {{\n{call}\n}}")
    if not c.owns:
        bound_to = {"generic": "[T: Copy] "}.get(c.kind)
        out += [f"sup {bound_to or given}{title} ext Copy {{ }}" for given, title in copied]
    return out


def indent(lines: list[str]) -> str:
    out, depth = [], 0
    for line in (part for text in lines for part in text.split("\n")):
        depth -= line.startswith("}")
        out.append("    " * depth + line)
        depth += line.count("{") - line.count("}") + line.startswith("}")
    return "\n".join(out)


def write_case(c: Case) -> tuple[str, list[str]]:
    n, code = c.number, OPS[c.op](c)
    top = declared(c)
    for name, seed in (("one", 1), ("two", 2)) if c.kind != "gen" else ():
        top.append(f"fun {name}{n}() -> {c.type} {{ ret black_box({c.literal(seed)}) }}")
    top += [f"fun see{n}(v: &{c.type}) -> Void {{"]
    top += [line for key, _, v in c.parts(1) for line in read(key, v, f"v.{key}")] + ["}"]
    body = [re.sub(r"\b(one|two|see)\(", rf"\g<1>{n}(", line) for line in code.body]
    text = indent([f"# {c.name}", *top, *code.top, f"fun run{n}() -> Void {{", *body, "}"])
    return text + "\n", code.want


def write_program(out: Path, name: str, cases: list[Case]) -> dict:
    parts, want = [PRELUDE], {}
    for c in cases:
        text, want[c.number] = write_case(c)
        parts.append(text)
    calls = [line for c in cases for line in (f'println("run {c.number}")', f"run{c.number}()")]
    parts.append(indent(["fun main() -> Void {", *calls, 'println("end")', "}"]))
    (out / f"{name}.spp").write_text("\n".join(parts) + "\n")
    return {"want": want, "known": bug_of(cases[0])}


def emit(out: Path, only: set[int]) -> None:
    check_abis()
    out.mkdir(parents=True, exist_ok=True)
    cases = all_cases()
    manifest = {}
    if only:
        manifest = {f"one{n:04}": write_program(out, f"one{n:04}", [cases[n]]) for n in sorted(only)}
    else:
        together = [c for c in cases if bug_of(c) is None]
        for index, batch in enumerate(itertools.batched(together, PER_PROGRAM, strict=False)):
            manifest[f"all{index:02}"] = write_program(out, f"all{index:02}", list(batch))
        # A known failure takes its program with it, so each has its own.
        for c in cases:
            if bug_of(c) is not None:
                manifest[f"known{c.number:04}"] = write_program(out, f"known{c.number:04}", [c])
    (out / "manifest.json").write_text(json.dumps(manifest, indent=1))
    print(f"{sum(len(p['want']) for p in manifest.values())} cases, {len(manifest)} programs")


# -- Judging ----------------------------------------------------------------------------------------------------------

MODES = ("dev", "rel")


def modes_of(program: dict) -> tuple[str, ...]:
    """A known failure is only built at dev: it is there to say when it is fixed."""
    return MODES if program["known"] is None else MODES[:1]


def outcome(out: Path, program: str, mode: str) -> tuple[str, str]:
    log = (out / f"{program}.{mode}.log").read_text(errors="replace")
    log = re.sub(r"\x1b\[[0-9;]*m", "", log).replace("\r", "\n")
    return (out / f"{program}.{mode}.status").read_text().strip(), log


def problem(log: list[str], want: list[str]) -> str | None:
    """What is wrong with a case's lines, if anything."""
    alive: Counter[str] = Counter()
    for line in log:
        kind, _, number = line.partition(" ")
        if kind == "make":
            alive[number] += 1
        elif kind == "drop":
            alive[number] -= 1
            if alive[number] < 0:
                return f"{number} dropped when not held"
        elif kind == "held" and alive[number] < 1:
            return f"{number} read when not held"
        elif kind == "gone" and alive.total():
            return "not dropped by drop()"
    ran = [line for line in log if not line.startswith("drop ")]
    for i, (got, wanted) in enumerate(itertools.zip_longest(ran, want)):
        if got != wanted:
            return f'line {i + 1} is "{got}", not "{wanted}"'
    return f"never dropped: {+alive}" if alive.total() else None


def found(out: Path, name: str, program: dict, mode: str) -> dict[int, str]:
    """The cases of a program that went wrong, and how."""
    status, log = outcome(out, name, mode)
    if status.startswith("build-failed"):
        why = re.search(r"^(E\d+: .*|Internal Compiler Error: .*|Expected .*, got .*)", log, re.MULTILINE)
        return dict.fromkeys(map(int, program["want"]), f"{why.group(1) if why else 'no error shown'} ({status})")
    runs: dict[str, list[str]] = {}
    for line in log.splitlines():
        if line.startswith("run ") or line == "end":
            current = runs.setdefault(line.removeprefix("run "), [])
        elif runs:
            current.append(line)
    wrong = {}
    for n, want in program["want"].items():
        why = problem(runs[n], want) if n in runs else "did not run"
        if status != "0" and len(program["want"]) == 1:
            why = f"exit {status}; {why}"
        if why is not None:
            wrong[int(n)] = why
    if status != "0" and not wrong:
        wrong[int(list(program["want"])[-1])] = f"exit {status}"
    return wrong


def split(out: Path) -> None:
    cases = all_cases()
    manifest = json.loads((out / "manifest.json").read_text())
    for name, program in list(manifest.items()):
        if len(program["want"]) > 1 and any(outcome(out, name, mode)[0] != "0" for mode in modes_of(program)):
            del manifest[name]
            for n in map(int, program["want"]):
                manifest[f"one{n:04}"] = write_program(out, f"one{n:04}", [cases[n]])
                print(f"one{n:04}")
    (out / "manifest.json").write_text(json.dumps(manifest, indent=1))


def judge(out: Path) -> int:
    cases = all_cases()
    manifest = json.loads((out / "manifest.json").read_text())
    right = known = failed = 0
    for name, program in manifest.items():
        wrong = {mode: found(out, name, program, mode) for mode in modes_of(program)}
        bad = {n for each in wrong.values() for n in each}
        if program["known"] is not None:
            known += bool(bad)
            if not bad:
                failed += 1
                print(
                    f"FIXED {program['known']} ({cases[int(next(iter(program['want'])))].name}): take it out of KNOWN"
                )
            continue
        right += len(program["want"]) - len(bad)
        failed += len(bad)
        for n in sorted(bad):
            whys = {mode: each[n] for mode, each in wrong.items() if n in each}
            if len(set(whys.values())) == 1 and len(whys) == len(MODES):
                whys = {"dev, rel": next(iter(whys.values()))}
            print(f"FAIL  case {n} ({cases[n].name}): " + "; ".join(f"[{mode}] {why}" for mode, why in whys.items()))
    print(f"{right} right, {known} known to fail, {failed} failed")
    return 1 if failed else 0


def main() -> int:
    match sys.argv[1:]:
        case ["emit", out, *only]:
            emit(Path(out), {int(number) for number in only})
            return 0
        case ["split", out]:
            split(Path(out))
            return 0
        case ["judge", out]:
            return judge(Path(out))
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())

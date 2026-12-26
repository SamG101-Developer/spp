#!/usr/bin/env python3
"""Calls between S++ and C, checked by what each side receives (run by "check-ffi-abi.sh").

"emit <dir>" writes one S++ program ("main.spp"), the "!ffi" package it calls ("stub.spp"), that package in C ("abi.c")
and a C program making the same calls ("control.c"), whose cases must all be right for the rest to mean anything. They cover every shape below passed and returned every way below. C compares each argument with the value S++
was given to send, and S++ hands each returned value back to C by pointer to compare. The program runs the one case the
environment variable "ABI_CASE" numbers, so that a crash is one case's.

"list" prints the cases, "number name" per line. "run <exe> <out> [runner ...]" runs them all, writes a line per case
to "out" ("ok name", or "BAD name: what was received"), and fails if any is wrong.
"""

from __future__ import annotations

import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field
from pathlib import Path

# Name -> (C type, S++ suffix, is a float).
SCALARS = {
    "S8": ("int8_t", "s8", False),
    "U8": ("uint8_t", "u8", False),
    "S16": ("int16_t", "s16", False),
    "U16": ("uint16_t", "u16", False),
    "S32": ("int32_t", "s32", False),
    "U32": ("uint32_t", "u32", False),
    "S64": ("int64_t", "s64", False),
    "U64": ("uint64_t", "u64", False),
    "F32": ("float", "f32", True),
    "F64": ("double", "f64", True),
    "Bool": ("_Bool", "", False),
}

# A struct is a list of field types: a scalar, another struct, or "(type, n)" for an array.
Field = str | tuple[str, int]
STRUCTS: dict[str, list[Field]] = {
    # Integers that share registers, by size.
    "C2": ["S8", "U8"],
    "C3": ["U8", "S8", "U8"],
    "C5": ["U8", "S8", "U8", "S8", "U8"],
    "C8": ["U8", "S8", "U8", "S8", "U8", "S8", "U8", "S8"],
    "H2": ["S16", "U16"],
    "H3": ["S16", "U16", "S16"],
    "I2": ["S32", "S32"],
    "I3": ["S32", "U32", "S32"],
    "I4": ["S32", "S32", "S32", "S32"],
    "I5": ["S32", "S32", "S32", "S32", "S32"],
    # Integers a register each, up to and past two.
    "L2": ["S64", "S64"],
    "L3": ["S64", "S64", "S64"],
    "L4": ["S64", "U64", "S64", "U64"],
    # Padding, before and after.
    "CI": ["S8", "S32"],
    "IC": ["S32", "S8"],
    "CL": ["U8", "S64"],
    "LC": ["S64", "U8"],
    "IL": ["S32", "S64"],
    "LI": ["S64", "S32"],
    "HCI": ["S16", "U8", "S32"],
    "BI": ["Bool", "S32"],
    # Floats, alike (some targets pass up to four in float registers).
    "F2": ["F32", "F32"],
    "F3": ["F32", "F32", "F32"],
    "F4": ["F32", "F32", "F32", "F32"],
    "F5": ["F32", "F32", "F32", "F32", "F32"],
    "D2": ["F64", "F64"],
    "D3": ["F64", "F64", "F64"],
    "D4": ["F64", "F64", "F64", "F64"],
    "D5": ["F64", "F64", "F64", "F64", "F64"],
    # Floats of two sizes, and floats with integers.
    "FD": ["F32", "F64"],
    "DF": ["F64", "F32"],
    "FI": ["F32", "S32"],
    "IF": ["S32", "F32"],
    "DI": ["F64", "S32"],
    "ID": ["S32", "F64"],
    "DL": ["F64", "S64"],
    "LD": ["S64", "F64"],
    "F2I": ["F32", "F32", "S32"],
    "DLD": ["F64", "S64", "F64"],
    # Nested structs and arrays, which C looks through.
    "NI": ["I2", "S32"],
    "NF": ["F2", "F2"],
    "NDI": ["DI", "S32"],
    "AC": [("U8", 4), "U8"],
    "AI": ["S32", ("S32", 2)],
    "AF": ["F32", ("F32", 3)],
    # One field, still a struct to C.
    "OC": ["U8"],
    "OI": ["S32"],
    "OL": ["S64"],
    "OF": ["F32"],
    "OD": ["F64"],
    "ON": ["OI"],
    "OA2": [("S32", 2)],
    "OA3": [("U8", 3)],
    "OA32": [("U8", 32)],
    "OAF": [("F32", 2)],
    "OS": ["I2"],
}


class Values:
    """Distinct values, negative and with the top bit set where the type has one, so a wrong extension shows."""

    def __init__(self) -> None:
        self.n = 0

    def next(self, ty: str) -> tuple[str, str]:
        """The next value of "ty", as C and as S++."""
        self.n += 1
        n = self.n
        _, suffix, is_float = SCALARS[ty]
        if ty == "Bool":
            return "1", "true"
        if is_float:
            return f"{n}.5{'f' if ty == 'F32' else ''}", f"{n}.5_{suffix}"
        bits = int(ty[1:])
        v = 2**bits - 1 - n % 100
        if ty[0] == "S":
            v = -(n % 100 + 3) if bits <= 8 else -(n * 7 + 2 ** (bits - 3))
        return f"{v}{'ULL' if ty == 'U64' else 'LL' if bits == 64 else ''}", f"{v}_{suffix}"


def c_type(ty: str) -> str:
    return SCALARS[ty][0] if ty in SCALARS else f"struct {ty}"


def spp_type(ty: str) -> str:
    return ty if ty in SCALARS else f"abi::{ty}"


def value(ty: Field, vals: Values, path: str) -> tuple[list[tuple[str, str, str]], str]:
    """A value of "ty": its leaves in C ("path", scalar type, value), and the S++ expression."""
    if isinstance(ty, tuple):
        parts = [value(ty[0], vals, f"{path}[{i}]") for i in range(ty[1])]
        return [leaf for p, _ in parts for leaf in p], f"[{', '.join(e for _, e in parts)}]"
    if ty in SCALARS:
        c, s = vals.next(ty)
        return [(path, ty, c)], s
    parts = [value(f, vals, f"{path}.f{i}") for i, f in enumerate(STRUCTS[ty])]
    args = ", ".join(f"f{i}={e}" for i, (_, e) in enumerate(parts))
    return [leaf for p, _ in parts for leaf in p], f"abi::{ty}({args})"


def scalars_of(ty: Field) -> set[str]:
    if isinstance(ty, tuple):
        return scalars_of(ty[0])
    if ty in SCALARS:
        return {ty}
    return set().union(*(scalars_of(f) for f in STRUCTS[ty]))


@dataclass
class Case:
    name: str
    params: list[str]
    ret: str | None = None
    as_value: bool = False
    by_pointer: bool = False
    number: int = field(default=0)


def make_cases() -> list[Case]:
    cases: list[Case] = []
    for s in STRUCTS:
        cases += [
            # The layout alone: S++ passes a pointer to its value.
            Case(f"{s}.by-pointer", [], s, by_pointer=True),
            Case(f"{s}.arg", [s]),
            Case(f"{s}.arg-between", ["S32", s, "S32"]),
            Case(f"{s}.arg-twice", [s, s]),
            # One or no integer register left, on targets with six and eight.
            Case(f"{s}.arg-after-5-ints", ["S64"] * 5 + [s, "S64"]),
            Case(f"{s}.arg-after-7-ints", ["S64"] * 7 + [s, "S64"]),
            Case(f"{s}.ret", [], s),
            Case(f"{s}.ret-and-arg", ["S32", s], s),
            Case(f"{s}.arg-by-value-call", [s], None, True),
            Case(f"{s}.ret-by-value-call", ["S32"], s, True),
        ]
        if scalars_of(s) & {"F32", "F64"}:
            cases.append(Case(f"{s}.arg-after-7-floats", ["F64"] * 7 + [s, "F64"]))
    for t in SCALARS:
        cases += [
            Case(f"{t}.arg", [t]),
            Case(f"{t}.arg-between", ["S32", t, "S64", t]),
            Case(f"{t}.arg-on-stack", ["S64"] * 9 + ["F64"] * 9 + [t, t, "S64"]),
            Case(f"{t}.ret", [], t),
            Case(f"{t}.arg-by-value-call", [t, t], None, True),
            Case(f"{t}.ret-by-value-call", ["S32"], t, True),
        ]
    for i, c in enumerate(cases):
        c.number = i + 1
    return cases


CASES = make_cases()


def emit(out: Path) -> None:
    c = [
        "#include <stdint.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n",
        'int32_t abi_pick(void) { const char *n = getenv("ABI_CASE"); return n ? atoi(n) : 0; }\n',
        'static void i(int ok, const char *at, long long got) { if (!ok) printf("BAD %s=%lld\\n", at, got); }',
        'static void f(int ok, const char *at, double got) { if (!ok) printf("BAD %s=%g\\n", at, got); }',
        'static void done(void) { puts("done"); fflush(stdout); }\n',
    ]
    stub = ['!public\n!ffi(symbol="abi_pick")\nfun pick() -> S32 { }\n']
    for name, fields in STRUCTS.items():
        c_fields, s_fields = [], []
        for i, ty in enumerate(fields):
            base, n = ty if isinstance(ty, tuple) else (ty, 0)
            c_fields.append(f"{c_type(base)} f{i}{f'[{n}]' if n else ''};")
            s_fields.append(f"  !public f{i}: {f'[{base}; {n}_uz]' if n else base}")
        c.append(f"struct {name} {{ {' '.join(c_fields)} }};")
        stub.append(f"!public\n!ffi\ncls {name} {{\n" + "\n".join(s_fields) + "\n}\n")

    main, control = [], ['#include "abi.c"\n']
    for case in CASES:
        k, vals = case.number, Values()
        args, checks = [], []
        for i, ty in enumerate(case.params):
            leaves, expr = value(ty, vals, f"a{i}")
            args.append(expr)
            checks += leaves
        ret_c, ret_s = (c_type(case.ret), case.ret) if case.ret else ("int32_t", "S32")
        ret_leaves, ret_expr = value(case.ret, vals, "r") if case.ret else ([("r", "S32", f"{k}")], f"{k}_s32")

        def compare(leaves: list[tuple[str, str, str]]) -> str:
            return " ".join(f'{"f" if SCALARS[t][2] else "i"}({p} == {v}, "{p}", {p});' for p, t, v in leaves)

        c_params = ", ".join(f"{c_type(t)} a{i}" for i, t in enumerate(case.params)) or "void"
        sets = " ".join(f"{p} = {v};" for p, _, v in ret_leaves)
        c.append(
            f"{ret_c} abi_f{k}({c_params}) {{ {compare(checks)} {ret_c} r; memset(&r, 0, sizeof r); {sets} return r; }}"
        )
        by_ptr = compare([(p.replace("r", "(*r)", 1), t, v) for p, t, v in ret_leaves])
        c.append(f"int32_t abi_c{k}({ret_c} const *r) {{ {by_ptr} done(); return 0; }}")

        s_params = ", ".join(f"a{i}: {t}" for i, t in enumerate(case.params))
        stub.append(f'!public\n!ffi(symbol="abi_f{k}")\nfun f{k}({s_params}) -> {ret_s} {{ }}\n')
        stub.append(f'!public\n!ffi(symbol="abi_c{k}")\nfun c{k}(r: &{ret_s}) -> S32 {{ }}\n')

        c_args = ", ".join(
            f"({c_type(t)}){{{', '.join(v for p, _, v in checks if p.startswith(f'a{i}') and p[len(f'a{i}') :][:1] in ('', '.'))}}}"
            for i, t in enumerate(case.params)
        )
        fn = f"abi_f{k}"
        if case.as_value:
            fn = f"(*(__typeof__(abi_f{k}) *volatile[]){{abi_f{k}}})"
        c_call = f"({ret_c}){{{', '.join(v for _, _, v in ret_leaves)}}}" if case.by_pointer else f"{fn}({c_args})"
        control.append(f"void t{k}(void) {{ {ret_c} r = {c_call}; abi_c{k}(&r); }}")

        main.append(f"# {case.name}")
        call = f"abi::f{k}({', '.join(args)})"
        if case.as_value:
            tys = [spp_type(t) for t in case.params]
            names = [f"a{i}" for i in range(len(tys))]
            main.append(
                f"fun v{k}(f: std::function::FunRef[({', '.join(tys)}{',' if len(tys) == 1 else ''}), {spp_type(ret_s)}], "
                + ", ".join(f"{n}: {t}" for n, t in zip(names, tys, strict=True))
                + f") -> {spp_type(ret_s)} {{ ret f({', '.join(names)}) }}"
            )
            call = f"v{k}(abi::f{k}, {', '.join(args)})"
        if case.by_pointer:
            call = ret_expr
        main.append(f"fun t{k}() -> Void {{\n  let r = {call}\n  let e = abi::c{k}(&r)\n}}\n")

    main.append("!public\nfun main() -> Void {\n  let n = abi::pick()")
    main += [f"  case n == {case.number}_s32 {{ t{case.number}() }}" for case in CASES]
    main.append("}")

    control.append("int main(void) { switch (abi_pick()) {")
    control += [f"case {case.number}: t{case.number}(); break;" for case in CASES]
    control.append("} return 0; }")

    out.mkdir(parents=True, exist_ok=True)
    (out / "abi.c").write_text("\n".join(c) + "\n")
    (out / "control.c").write_text("\n".join(control) + "\n")
    (out / "stub.spp").write_text("\n".join(stub))
    (out / "main.spp").write_text("\n".join(main) + "\n")


def run_case(case: Case, command: list[str]) -> str:
    env = {**os.environ, "ABI_CASE": str(case.number)}
    try:
        got = subprocess.run(
            command, env=env, capture_output=True, text=True, errors="replace", timeout=30, check=False
        )
    except subprocess.TimeoutExpired:
        return f"BAD {case.name}: timed out"
    lines = got.stdout.splitlines()
    bad = [line[4:] for line in lines if line.startswith("BAD ")]
    if got.returncode != 0 or "done" not in lines:
        bad.append(f"stopped ({got.returncode})")
    return f"BAD {case.name}: {', '.join(bad)}" if bad else f"ok {case.name}"


def run(exe: str, out: Path, runner: list[str]) -> int:
    with ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as pool:
        lines = list(pool.map(lambda case: run_case(case, [*runner, exe]), CASES))
    out.write_text("\n".join(lines) + "\n")

    bad = [line for line in lines if line.startswith("BAD ")]
    print(f"{len(lines) - len(bad)} of {len(lines)} right")
    for line in bad[:20]:
        print(f"  {line}")
    return 1 if bad else 0


if __name__ == "__main__":
    match sys.argv[1:]:
        case ["emit", directory]:
            emit(Path(directory))
        case ["list"]:
            print("\n".join(f"{c.number} {c.name}" for c in CASES))
        case ["run", program, results, *runner]:
            sys.exit(run(program, Path(results), runner))
        case _:
            sys.exit(__doc__)

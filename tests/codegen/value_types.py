#!/usr/bin/env python3
"""The cases of check-value-types.sh: a type holding a compile-time value, spelled every way, everywhere, then used.

Each case writes one value ("VALUES") in a type somewhere ("PLACES") and uses what has that type ("USES"). No expected
output is written by hand: a case must do what the one of a plain number does, whether that is to print something or to
be refused with an error. A case has classes of its own, so no other case makes its instances for it.

  value_types.py emit <out-dir> [case ...]   write the programs and their manifest (only the cases named, one each)
  value_types.py split <out-dir>             write each case of a program that failed as a program of its own
  value_types.py judge <out-dir>             read each program's build and run
"""

import itertools
import json
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path
from types import FunctionType

PER_PROGRAM = 60

PRELUDE = """\
use std::console::println

cls Cfg { !public w: U32 }
sup Cfg ext std::copy::Copy { }

cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
cmp fun same[T](v: T) -> T { ret v }
cmp fun pair() -> (U32, U32) { ret (4_u32, 7_u32) }

cls W { }
sup W {
  !public cmp lit: U32 = 4_u32
  !public cmp call: U32 = own(3_u32)
  !public cmp fun make() -> U32 { ret 4_u32 }
}

cmp named: U32 = 4_u32
cmp named_call: U32 = own(3_u32)
"""

# Declared after every case.
POSTLUDE = """\
cmp fun late(k: U32) -> U32 { ret own(k) }
"""

OTHER = """\
!public
cmp fun far(k: U32) -> U32 { ret k + 1_u32 }

!public
cmp far_call: U32 = far(3_u32)
"""


# -- Values -----------------------------------------------------------------------------------------------------------


@dataclass(frozen=True)
class Kind:
    """A type a value can have: its literal, another value of it, and how a "U32" is read out of one."""

    type: str
    literal: str
    other: str
    read: str


KINDS = {
    "number": Kind("U32", "4_u32", "5_u32", "{}"),
    "tuple": Kind("(U32, U32)", "(4_u32, 7_u32)", "(5_u32, 7_u32)", "{}.0"),
    "array": Kind("[U32; 2_uz]", "[4_u32, 7_u32]", "[5_u32, 7_u32]", "{}[0_uz]@"),
    "object": Kind("Cfg", "Cfg(w=4_u32)", "Cfg(w=5_u32)", "{}.w"),
}

# Each spelling of its kind's literal. One naming "k" is written where "k" is a parameter ("Case.given").
VALUES = {
    "literal": ("number", "4_u32"),
    "operation": ("number", "3_u32 + 1_u32"),
    "named": ("number", "named"),
    "named-call": ("number", "named_call"),
    "member": ("number", "W::lit"),
    "member-call": ("number", "W::call"),
    "call": ("number", "own(3_u32)"),
    "nested-call": ("number", "own(own(2_u32))"),
    "call-operation": ("number", "own(2_u32) + 1_u32"),
    "static-method": ("number", "W::make()"),
    "generic-call": ("number", "same(4_u32)"),
    "method": ("number", "3_u32.add(1_u32)"),
    "late-call": ("number", "late(3_u32)"),
    "far-call": ("number", "other::m::far(3_u32)"),
    "far-named-call": ("number", "other::m::far_call"),
    "tuple": ("tuple", "(4_u32, 7_u32)"),
    "tuple-of-call": ("tuple", "(own(3_u32), 7_u32)"),
    "tuple-call": ("tuple", "pair()"),
    "array": ("array", "[4_u32, 7_u32]"),
    "array-of-call": ("array", "[own(3_u32), 7_u32]"),
    "object": ("object", "Cfg(w=4_u32)"),
    "object-of-call": ("object", "Cfg(w=own(3_u32))"),
    "open": ("number", "k"),
    "open-operation": ("number", "k + 1_u32"),
    "open-call": ("number", "own(k)"),
    "open-nested-call": ("number", "own(own(k - 1_u32))"),
    "open-call-operation": ("number", "own(k - 1_u32) + 1_u32"),
    "open-generic-call": ("number", "same(k + 1_u32)"),
    "open-method": ("number", "k.add(1_u32)"),
    "open-tuple-of-call": ("tuple", "(own(k), 7_u32)"),
}


# -- Uses -------------------------------------------------------------------------------------------------------------

# What is done with "{b}", which has the type; each gives a "U32".
USES = {
    "attribute": "{b}.a",
    "method": "{b}.always()",
    "read-back": "{b}.value()",
    "infer": "take{i}(&{b})",
    "to-literal": "lit{i}(&{b})",
}


@dataclass(frozen=True)
class Case:
    number: int
    place: str
    value: str
    use: str

    @property
    def name(self) -> str:
        return f"{self.place}, {self.value}, {self.use}"

    @property
    def kind(self) -> Kind:
        return KINDS[VALUES[self.value][0]]

    @property
    def cls(self) -> str:
        return f"Box{self.number}"

    @property
    def type(self) -> str:
        return f"{self.cls}[U32, {VALUES[self.value][1]}]"

    def of(self, value: str) -> str:
        return f"{self.cls}[U32, {value}]"

    @property
    def given(self) -> str:
        """What "k" is, for the value to be 4."""
        return "4_u32" if self.value == "open" else "3_u32"

    @property
    def made(self) -> str:
        return f"{self.of(self.kind.literal)}(a=7_u32)"

    def used(self, what: str) -> str:
        return USES[self.use].format(b=what, i=self.number)


# -- Places -----------------------------------------------------------------------------------------------------------

# The declarations a place needs, and the body of the function that runs it, giving a "U32".
Written = tuple[str, str]


def place_let(c: Case) -> Written:
    return "", f"let b: {c.type} = {c.made}\n  ret {c.used('b')}"


def place_initialiser(c: Case) -> Written:
    return "", f"let b = {c.type}(a=7_u32)\n  ret {c.used('b')}"


def place_parameter(c: Case) -> Written:
    return f"fun f{c.number}(b: {c.type}) -> U32 {{ ret {c.used('b')} }}", f"ret f{c.number}({c.made})"


def place_method_parameter(c: Case) -> Written:
    decls = f"cls On{c.number} {{ }}\nsup On{c.number} {{ !public fun f(&self, b: {c.type}) -> U32 {{ ret {c.used('b')} }} }}"
    return decls, f"ret On{c.number}().f({c.made})"


def place_return(c: Case) -> Written:
    return f"fun f{c.number}() -> {c.type} {{ ret {c.made} }}", f"let b = f{c.number}()\n  ret {c.used('b')}"


def place_attribute(c: Case) -> Written:
    decls = f"cls Has{c.number} {{ !public h: {c.type} }}\nfun f{c.number}(o: Has{c.number}) -> U32 {{ ret {c.used('o.h')} }}"
    return decls, f"ret f{c.number}(Has{c.number}(h={c.made}))"


def place_alias(c: Case) -> Written:
    decls = f"type Alias{c.number} = {c.type}\nfun f{c.number}(b: Alias{c.number}) -> U32 {{ ret {c.used('b')} }}"
    return decls, f"ret f{c.number}({c.made})"


def place_alias_attribute(c: Case) -> Written:
    """An alias of an alias, written before it, that no function names: only the attribute does."""
    decls = (
        f"type Outer{c.number} = Inner{c.number}\n"
        f"cls Has{c.number} {{ !public h: Outer{c.number} }}\n"
        f"type Inner{c.number} = {c.type}\n"
        f"fun f{c.number}(o: Has{c.number}) -> U32 {{ ret {c.used('o.h')} }}"
    )
    return decls, f"ret f{c.number}(Has{c.number}(h={c.made}))"


def place_optional(c: Case) -> Written:
    decls = (
        f"fun f{c.number}(o: Opt[{c.type}]) -> U32 {{\n"
        f"  ret case o is Some(val) {{ {c.used('val')} }} else {{ 0_u32 }}\n}}"
    )
    return decls, f"ret f{c.number}(Some(val={c.made}))"


def place_array_element(c: Case) -> Written:
    return (
        f"fun f{c.number}(b: [{c.type}; 1_uz]) -> U32 {{ ret {c.used('b[0_uz]')} }}",
        f"ret f{c.number}([{c.made}])",
    )


def place_constant_type(c: Case) -> Written:
    return f"cmp c{c.number}: {c.type} = {c.made}", f"ret {c.used(f'c{c.number}')}"


def place_open_parameter(c: Case) -> Written:
    return (
        f"fun f{c.number}[cmp k: U32](b: {c.type}) -> U32 {{ ret {c.used('b')} }}",
        f"ret f{c.number}[{c.given}]({c.made})",
    )


def place_open_return(c: Case) -> Written:
    decls = f"fun f{c.number}[cmp k: U32]() -> {c.type} {{ ret {c.type}(a=7_u32) }}"
    return decls, f"let b = f{c.number}[{c.given}]()\n  ret {c.used('b')}"


def place_open_attribute(c: Case) -> Written:
    decls = f"cls Has{c.number}[cmp k: U32] {{ !public h: {c.type} }}"
    return decls, f"let o = Has{c.number}[{c.given}](h={c.made})\n  ret {c.used('o.h')}"


# Places that say themselves what is done with the type.


def place_variant(c: Case) -> Written:
    return f"fun f{c.number}(b: {c.type} or Str) -> U32 {{ ret 1_u32 }}", f"ret f{c.number}({c.made})"


def place_function_type(c: Case) -> Written:
    decls = f"fun f{c.number}(g: FunRef[(&{c.type},), U32]) -> U32 {{\n  let b = {c.made}\n  ret g(&b)\n}}"
    return decls, f"ret f{c.number}(lit{c.number})"


def place_class_default(c: Case) -> Written:
    value = VALUES[c.value][1]
    decls = (
        f"cls Dflt{c.number}[T, cmp n: {c.kind.type} = {value}] {{ !public a: T }}\n"
        f"fun f{c.number}(d: Dflt{c.number}[U32]) -> U32 {{ ret d.a }}"
    )
    return decls, f"ret f{c.number}(Dflt{c.number}[U32, {c.kind.literal}](a=7_u32))"


def place_function_default(c: Case) -> Written:
    value = VALUES[c.value][1]
    return (
        f"fun f{c.number}[cmp n: {c.kind.type} = {value}]() -> U32 {{ ret {c.kind.read.format('n')} }}",
        f"ret f{c.number}()",
    )


def place_sup_header(c: Case) -> Written:
    return f"sup {c.type} {{ !public fun only(&self) -> U32 {{ ret 5_u32 }} }}", f"ret {c.made}.only()"


def place_super_class(c: Case) -> Written:
    super_cls = f"Base{c.number}"
    decls = (
        f"cls {super_cls}[cmp n: {c.kind.type}] {{ }}\n"
        f"sup {super_cls}[{c.kind.literal}] {{ !public fun only(&self) -> U32 {{ ret 5_u32 }} }}\n"
        f"cls On{c.number} {{ }}\nsup On{c.number} ext {super_cls}[{VALUES[c.value][1]}] {{ }}"
    )
    return decls, f"ret On{c.number}().only()"


def place_function_value(c: Case) -> Written:
    """A function read as a value, with nothing calling it by name."""
    decls = (
        f"fun f{c.number}(b: {c.type}) -> U32 {{ ret b.a }}\n"
        f"fun g{c.number}(k: FunRef[({c.of(c.kind.literal)},), U32]) -> U32 {{ ret k({c.made}) }}"
    )
    return decls, f"ret g{c.number}(f{c.number})"


def place_generic_function_value(c: Case) -> Written:
    """The same, taken by a generic held to a function type."""
    decls = (
        f"fun f{c.number}(b: {c.type}) -> U32 {{ ret b.a }}\n"
        f"fun g{c.number}[F: FunRef[({c.of(c.kind.literal)},), U32]](k: F) -> U32 {{ ret k({c.made}) }}"
    )
    return decls, f"ret g{c.number}(f{c.number})"


def place_overload(c: Case) -> Written:
    decls = (
        f"fun f{c.number}(b: {c.type}) -> U32 {{ ret 1_u32 }}\n"
        f"fun f{c.number}(b: {c.of(c.kind.other)}) -> U32 {{ ret 2_u32 }}"
    )
    return decls, f"ret f{c.number}({c.made})"


# Programs to refuse.


def place_another_value(c: Case) -> Written:
    return f"fun f{c.number}(b: {c.type}) -> U32 {{ ret b.a }}", f"ret f{c.number}({c.of(c.kind.other)}(a=7_u32))"


def place_duplicate_function(c: Case) -> Written:
    decls = (
        f"fun f{c.number}(b: {c.type}) -> U32 {{ ret 1_u32 }}\n"
        f"fun f{c.number}(b: {c.of(c.kind.literal)}) -> U32 {{ ret 2_u32 }}"
    )
    return decls, "ret 0_u32"


USED_PLACES = [
    place_let,
    place_initialiser,
    place_parameter,
    place_method_parameter,
    place_return,
    place_attribute,
    place_alias,
    place_alias_attribute,
    place_optional,
    place_array_element,
    place_constant_type,
]
OPEN_PLACES = [place_open_parameter, place_open_return, place_open_attribute]
OWN_PLACES = [
    place_variant,
    place_function_type,
    place_class_default,
    place_function_default,
    place_sup_header,
    place_super_class,
    place_overload,
    place_function_value,
    place_generic_function_value,
]
REFUSED_PLACES = [place_another_value, place_duplicate_function]


def name_of(place: FunctionType) -> str:
    return place.__name__.removeprefix("place_").replace("_", "-")


PLACES = {name_of(place): place for place in USED_PLACES + OPEN_PLACES + OWN_PLACES + REFUSED_PLACES}
REFUSED = {name_of(place) for place in REFUSED_PLACES}


def all_cases() -> list[Case]:
    wanted = []
    for value in VALUES:
        is_open = value.startswith("open")
        for place in OPEN_PLACES if is_open else USED_PLACES:
            # A template's own body cannot say what "k" is, so "own(k)" is not its literal there.
            uses = [use for use in USES if not (place is place_open_parameter and use == "to-literal")]
            wanted += [(name_of(place), value, use) for use in uses]
        if not is_open:
            wanted += [(name_of(place), value, "itself") for place in OWN_PLACES + REFUSED_PLACES]
    # An open place's literal: what every open value is there.
    wanted += [
        (name_of(place), "literal", use)
        for place in OPEN_PLACES
        for use in USES
        if not (place is place_open_parameter and use == "to-literal")
    ]
    return [Case(number, *case) for number, case in enumerate(wanted)]


# -- Known failures ---------------------------------------------------------------------------------------------------

# Values worked out by running a call, which the compiler can only do once bodies are analysed.
CALLS = [
    "named-call",
    "call",
    "nested-call",
    "call-operation",
    "static-method",
    "generic-call",
    "method",
    "late-call",
    "far-call",
    "far-named-call",
    "tuple-of-call",
    "tuple-call",
    "array-of-call",
]


@dataclass(frozen=True)
class Known:
    """Cases an open bug (.triages/open-bugs.md, by number) fails: every use of these values in these places."""

    bug: int
    places: list[str]
    values: list[str]
    uses: list[str] = field(default_factory=lambda: [*USES, "itself"])


# The first that covers a case is its bug. A program of known failures that now does what it should fails the check, so
# an entry goes with the fix.
KNOWN = [
    Known(107, ["sup-header"], [*CALLS, "member-call", "object", "object-of-call"]),
    Known(107, ["super-class"], [*CALLS, "member-call", "object-of-call"]),
    Known(116, ["generic-function-value"], ["array", "array-of-call"]),
]


def bug_of(case: Case) -> int | None:
    return next(
        (
            known.bug
            for known in KNOWN
            if case.place in known.places and case.value in known.values and case.use in known.uses
        ),
        None,
    )


# -- Writing ----------------------------------------------------------------------------------------------------------


def write_case(c: Case) -> str:
    decls, body = PLACES[c.place](c)
    kind = c.kind
    return f"""\
cls {c.cls}[T, cmp n: {kind.type}] {{ !public a: T }}
sup [T, cmp n: {kind.type}] {c.cls}[T, n] {{
  !public fun always(&self) -> U32 {{ ret 1_u32 }}
  !public fun value(&self) -> U32 {{ ret {kind.read.format("n")} }}
}}
fun take{c.number}[cmp q: {kind.type}](b: &{c.cls}[U32, q]) -> U32 {{ ret {kind.read.format("q")} }}
fun lit{c.number}(b: &{c.of(kind.literal)}) -> U32 {{ ret b.a }}
{decls}
fun run{c.number}() -> U32 {{
  {body}
}}
"""


def write_program(out: Path, name: str, cases: list[Case]) -> dict:
    src = out / name / "src"
    (src / "other").mkdir(parents=True, exist_ok=True)
    (src / "other" / "m.spp").write_text(OTHER)
    calls = "".join(f'  println("{c.number} {{}}", run{c.number}())\n' for c in cases)
    parts = [PRELUDE, *(write_case(c) for c in cases), POSTLUDE, f"fun main() -> Void {{\n{calls}}}\n"]
    (src / "main.spp").write_text("\n".join(parts))
    return {"cases": [c.number for c in cases], "known": bug_of(cases[0])}


def emit(out: Path, only: set[int]) -> None:
    out.mkdir(parents=True, exist_ok=True)
    cases = all_cases()
    if only:
        manifest = {f"one{n:04}": write_program(out, f"one{n:04}", [cases[n]]) for n in sorted(only)}
    else:
        manifest = {}
        # Refused programs stop at the one error, and known failures at theirs, so neither can share with others.
        together = [c for c in cases if bug_of(c) is None and c.place not in REFUSED]
        for index, batch in enumerate(itertools.batched(together, PER_PROGRAM, strict=False)):
            manifest[f"all{index:02}"] = write_program(out, f"all{index:02}", list(batch))
        for c in cases:
            if bug_of(c) is None and c.place in REFUSED:
                manifest[f"one{c.number:04}"] = write_program(out, f"one{c.number:04}", [c])

        # Those of one bug and place share a program, which fails until the last of them is fixed. One to be refused
        # cannot: a single refusal would be taken for all of them.
        def shared(c: Case) -> tuple:
            return bug_of(c), c.place, c.number if c.place in REFUSED else -1

        known = sorted((c for c in cases if bug_of(c) is not None), key=shared)
        for _, group in itertools.groupby(known, key=shared):
            batch = list(group)
            name = f"known{batch[0].number:04}"
            manifest[name] = write_program(out, name, batch)
    (out / "manifest.json").write_text(json.dumps(manifest, indent=1))
    print(f"{sum(len(p['cases']) for p in manifest.values())} cases, {len(manifest)} programs")


# -- Judging ----------------------------------------------------------------------------------------------------------


def status_of(out: Path, program: str) -> str:
    return (out / f"{program}.status").read_text().strip()


def log_of(out: Path, program: str) -> str:
    return re.sub(r"\x1b\[[0-9;]*m", "", (out / f"{program}.log").read_text(errors="replace")).replace("\r", "\n")


def split(out: Path) -> None:
    cases = all_cases()
    manifest = json.loads((out / "manifest.json").read_text())
    for name, program in list(manifest.items()):
        if program["known"] is None and len(program["cases"]) > 1 and status_of(out, name) != "0":
            del manifest[name]
            for n in program["cases"]:
                manifest[f"one{n:04}"] = write_program(out, f"one{n:04}", [cases[n]])
                print(f"one{n:04}")
    (out / "manifest.json").write_text(json.dumps(manifest, indent=1))


def results(out: Path, program: str, numbers: list[int]) -> dict[int, str]:
    """What each case did: what it printed, or how its program ended."""
    status, log = status_of(out, program), log_of(out, program)
    if status.startswith("build-failed"):
        # The first error's code says which refusal it was; a crash shows none.
        found = re.search(r"^(E\d+): .*|Internal Compiler Error: .*", log, re.MULTILINE)
        shown = found.group(1) or found.group(0) if found else f"no error shown ({status})"
        return dict.fromkeys(numbers, f"refused: {shown}")
    if status != "0":
        return dict.fromkeys(numbers, f"exit code {status}")
    printed = dict(line.split(" ", 1) for line in log.splitlines() if re.fullmatch(r"\d+ \d+", line))
    return {n: "gives " + printed.get(str(n), "nothing") for n in numbers}


def judge(out: Path) -> int:
    cases = all_cases()
    manifest = json.loads((out / "manifest.json").read_text())
    did = {name: results(out, name, program["cases"]) for name, program in manifest.items()}
    literal = {
        (cases[n].place, cases[n].use): what
        for each in did.values()
        for n, what in each.items()
        if cases[n].value == "literal"
    }

    def wrong(n: int, what: str) -> str | None:
        c = cases[n]
        wanted = literal.get((c.place, c.use))
        if wanted is None:
            return "its literal was not run"
        if what != wanted:
            return f"{what}; the literal {wanted}"
        # A literal that does the wrong thing itself is no measure.
        return None if what.startswith("refused: E" if c.place in REFUSED else "gives ") else what

    failed = known = right = 0
    for name, program in manifest.items():
        found = {n: why for n, what in did[name].items() if (why := wrong(n, what)) is not None}
        if program["known"] is None:
            right += len(program["cases"]) - len(found)
            failed += len(found)
            for n, why in found.items():
                print(f"FAIL  case {n} ({cases[n].name}): {why}")
        elif found:
            known += len(program["cases"])
        else:
            failed += 1
            names = "; ".join(cases[n].name for n in program["cases"])
            print(f"FIXED bug {program['known']} ({names}): take it out of KNOWN")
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

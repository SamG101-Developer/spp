#!/usr/bin/env python3
"""The cases of check-ownership.sh: values built from others, and what is dropped when the building is cut short.

Each case builds one value ("Shape") from parts ("Part"), one of which may leave before it is done ("Stop"), somewhere
("Place"). It runs twice, leaving and not. A program logs each value made, dropped and used, and no expected output is
written by hand. The judge asks of every run that:

  - parts run in the order written, up to where the run leaves;
  - every value made is dropped once, after it was made, and nothing else is dropped;
  - whatever takes the parts sees all of them alive, and is reached exactly when the run does not leave.

  ownership.py emit <out-dir> [case ...]   write the programs and their manifest (only the cases named)
  ownership.py judge <out-dir>             read each program's build and run
"""

import itertools
import json
import random
import sys
from collections import Counter
from collections.abc import Callable
from dataclasses import dataclass, field
from pathlib import Path

PER_PROGRAM = 60

PRELUDE = """\
use std::console::println

cls Noisy {
    !public n: S32
}

sup Noisy ext std::ops::drop::Drop {
    fun drop(self) -> Void { println("drop {}", self.n) }
}

cls Holds {
    !public d: Noisy
    !public n: S32
}

cls Owns {
    !public d: Noisy
}

sup Owns ext std::ops::drop::Drop {
    fun drop(self) -> Void { let n = self.d.n }
}

fun make(n: S32) -> Noisy {
    println("make {}", n)
    ret Noisy(n=n)
}

fun step(n: S32) -> S32 {
    println("step {}", n)
    ret n
}

fun same(d: Noisy) -> Noisy { ret d }
fun at(n: S32) -> USize { ret 0_uz }

sup Noisy ext std::ops::add::Add[Noisy, Noisy] {
    fun add(self, that: Noisy) -> Noisy {
        println("used")
        ret self
    }
}
"""


@dataclass
class Code:
    """What a part or a shape adds to its case."""

    expr: str = ""
    type: str = "Noisy"
    # Another value of the type, around the "Noisy" it owns.
    other: str = "{}"
    setup: list[str] = field(default_factory=list)
    top: list[str] = field(default_factory=list)
    # Events of the setup, then of the expression, in order.
    before: list[str] = field(default_factory=list)
    events: list[str] = field(default_factory=list)
    # The values that must be alive when the whole is used.
    alive: list[int] = field(default_factory=list)
    # Whether it is a statement of its own, and where "used" is logged: by what takes the parts, by a line after it, or
    # nowhere (a value going nowhere).
    statement: bool = False
    used: str = "taker"


class Ids:
    def __init__(self) -> None:
        self._next = itertools.count(1)

    def __call__(self) -> int:
        return next(self._next)


# -- Parts ------------------------------------------------------------------------------------------------------------


def part_variable(ids: Ids) -> Code:
    i = ids()
    return Code(f"a{i}", setup=[f"let a{i} = make({i})"], before=[f"make {i}"], alive=[i])


def part_element(ids: Ids) -> Code:
    i, j = ids(), ids()
    made = [f"make {i}", f"make {j}"]
    return Code(f"p{i}.0", setup=[f"let p{i} = (make({i}), make({j}))"], before=made, alive=[i, j])


def part_attribute(ids: Ids) -> Code:
    i = ids()
    return Code(f"h{i}.d", setup=[f"let h{i} = Holds(d=make({i}), n=1)"], before=[f"make {i}"], alive=[i])


def part_temporary(ids: Ids) -> Code:
    i = ids()
    return Code(f"make({i})", events=[f"make {i}"], alive=[i])


def part_temporary_element(ids: Ids) -> Code:
    """Taken off a literal no one keeps, which moved a variable in; its other element is dropped."""
    i, j = ids(), ids()
    before, events = [f"make {i}"], [f"make {j}"]
    return Code(f"(a{i}, make({j})).0", setup=[f"let a{i} = make({i})"], before=before, events=events, alive=[i])


def part_passed(ids: Ids) -> Code:
    code = part_variable(ids)
    code.expr = f"same({code.expr})"
    return code


def part_block(ids: Ids) -> Code:
    i = ids()
    return Code(f"{{\nlet t = make({i})\nt\n}}", events=[f"make {i}"], alive=[i])


def part_branch(ids: Ids) -> Code:
    code = part_variable(ids)
    code.expr = f"case yes {{ {code.expr} }} else {{ make({ids()}) }}"
    return code


def part_literal(ids: Ids) -> Code:
    code = part_variable(ids)
    code.expr, code.type, code.other = f"({code.expr}, 7)", "(Noisy, S32)", "({}, 0)"
    return code


def part_literal_reads_first(ids: Ids) -> Code:
    """An element reads what a later one moves: in the order written, it is still there."""
    code = part_variable(ids)
    code.expr, code.type, code.other = f"({code.expr}.n, same({code.expr}))", "(S32, Noisy)", "(0, {})"
    return code


def part_literal_temporary(ids: Ids) -> Code:
    code = part_temporary(ids)
    code.expr, code.type, code.other = f"({code.expr}, 7)", "(Noisy, S32)", "({}, 0)"
    return code


def part_object(ids: Ids) -> Code:
    """One with a "drop" of its own, which has to be run whole."""
    code = part_variable(ids)
    code.expr, code.type, code.other = f"Owns(d={code.expr})", "Owns", "Owns(d={})"
    return code


def part_widened(ids: Ids) -> Code:
    """Given to a variant: held as itself, then as the variant's member."""
    code = part_temporary(ids)
    code.type = "Noisy or Bool"
    return code


def part_borrow(ids: Ids) -> Code:
    code = part_variable(ids)
    code.expr, code.type = f"&{code.expr}", "&Noisy"
    return code


def part_borrow_temporary(ids: Ids) -> Code:
    code = part_temporary(ids)
    code.expr, code.type = f"&{code.expr}", "&Noisy"
    return code


PARTS: dict[str, Callable[[Ids], Code]] = {
    name.removeprefix("part_"): make for name, make in list(globals().items()) if name.startswith("part_")
}
BORROWS = {"borrow", "borrow_temporary"}
OWNED_NOISY = set(PARTS) - BORROWS - {"literal", "literal_reads_first", "literal_temporary", "object", "widened"}
RECEIVERS = {"variable", "element", "attribute", "temporary", "temporary_element", "passed"}

# -- Stops ------------------------------------------------------------------------------------------------------------

# How a part leaves, given what it is worth if it does not. "{when}" is the condition it leaves on. A "ret" leaves a
# block with a value of its own ("{own}") too.
STOPS = {
    "never": "step({n})",
    "early_return": "o?",
    "ret": "{{\nlet t = (make({own}), 1)\ncase {when} {{ ret None }} else {{ {n} }}\n}}",
    "skip": "case {when} {{ skip }} else {{ {n} }}",
    "exit": "case {when} {{ exit }} else {{ {n} }}",
    "exit_exit": "case {when} {{ exit exit }} else {{ {n} }}",
    "exit_inner": "loop true {{ exit {n} }}",
    "gen": "{{\ngen 1\n{n}\n}}",
}
IN_LOOP = {"skip", "exit", "exit_exit"}
NEVER_LEAVES = {"never", "exit_inner"}

# -- Shapes -----------------------------------------------------------------------------------------------------------

type Shape = Callable[[int, list[Code], Ids], Code]


def joined(parts: list[Code]) -> Code:
    out = Code(type="S32")
    for part in parts:
        out.setup += part.setup
        out.before += part.before
        out.events += part.events
        out.alive += part.alive
    return out


def params(parts: list[Code]) -> str:
    return ", ".join(f"x{i}: {part.type}" for i, part in enumerate(parts))


USED = '{ println("used")\nret 0 }'


def shape_call(case: int, parts: list[Code], _ids: Ids) -> Code:
    out = joined(parts)
    out.top = [f"fun f{case}({params(parts)}) -> S32 {USED}"]
    out.expr = f"f{case}({', '.join(part.expr for part in parts)})"
    return out


def shape_call_named(case: int, parts: list[Code], _ids: Ids) -> Code:
    out = joined(parts)
    names = [f"x{i}: {part.type}" for i, part in enumerate(parts)]
    out.top = [f"fun f{case}({', '.join(reversed(names))}) -> S32 {USED}"]
    out.expr = f"f{case}({', '.join(named(i, part) for i, part in enumerate(parts))})"
    return out


def named(i: int, part: Code) -> str:
    borrow = "&" if part.expr.startswith("&") else ""
    return f"x{i}={borrow}{part.expr.removeprefix('&')}"


def shape_method(case: int, parts: list[Code], _ids: Ids) -> Code:
    out = joined(parts)
    rest = "".join(f", x{i}: {part.type}" for i, part in enumerate(parts[1:]))
    out.top = [f"sup Noisy {{\n!public\nfun m{case}(self{rest}) -> S32 {USED}\n}}"]
    out.expr = f"{parts[0].expr}.m{case}({', '.join(part.expr for part in parts[1:])})"
    return out


def shape_closure(case: int, parts: list[Code], ids: Ids) -> Code:
    held = part_variable(ids)
    out = joined([held, *parts])
    out.setup.append(f'let c = |{params(parts)} caps {held.expr}| -> S32 {{ println("used")\n{held.expr}.n }}')
    out.expr = f"c({', '.join(part.expr for part in parts)})"
    return out


def shape_spread(case: int, parts: list[Code], _ids: Ids) -> Code:
    out = joined(parts)
    out.top = [f"fun f{case}({params(parts)}) -> S32 {USED}"]
    spread = ", ".join(part.expr for part in parts[:-1]) + ("," if len(parts) == 2 else "")
    out.expr = f"f{case}(..({spread}), {parts[-1].expr})"
    return out


def shape_tuple(_case: int, parts: list[Code], _ids: Ids) -> Code:
    out = joined(parts)
    out.expr, out.type = f"({', '.join(part.expr for part in parts)})", "built"
    out.used = "after"
    return out


def shape_array(_case: int, parts: list[Code], _ids: Ids) -> Code:
    out = joined(parts)
    out.expr, out.type = f"[{', '.join(part.expr for part in parts)}]", "built"
    out.used = "after"
    return out


def shape_object(case: int, parts: list[Code], _ids: Ids) -> Code:
    out = joined(parts)
    attrs = "\n".join(f"!public x{i}: {part.type}" for i, part in enumerate(parts))
    out.top = [f"cls C{case} {{\n{attrs}\n}}"]
    out.expr, out.type = f"C{case}({', '.join(named(i, part) for i, part in enumerate(parts))})", "built"
    out.used = "after"
    return out


def shape_assign(_case: int, parts: list[Code], _ids: Ids) -> Code:
    out = joined(parts)
    out.setup += [f"let mut t{i}: {part.type}" for i, part in enumerate(parts)]
    out.expr = f"{', '.join(f't{i}' for i in range(len(parts)))} = {', '.join(part.expr for part in parts)}"
    out.statement, out.used = True, "after"
    return out


def shape_assign_over(_case: int, parts: list[Code], ids: Ids) -> Code:
    out = joined(parts)
    for i, part in enumerate(parts):
        old = ids()
        value = "0" if part.type == "S32" else part.other.format(f"make({old})")
        out.setup.append(f"let mut t{i}: {part.type} = {value}")
        out.before += [] if part.type == "S32" else [f"make {old}"]
    out.expr = f"{', '.join(f't{i}' for i in range(len(parts)))} = {', '.join(part.expr for part in parts)}"
    out.statement, out.used = True, "after"
    return out


def shape_call_spread_last(case: int, parts: list[Code], _ids: Ids) -> Code:
    """A spread of a call's result, after another argument: "f(a, ..g(b, o?))"."""
    out = joined(parts)
    rest = parts[1:]
    types = ", ".join(part.type for part in rest) + ("," if len(rest) == 1 else "")
    values = ", ".join(f"x{i}" for i in range(len(rest))) + ("," if len(rest) == 1 else "")
    out.top = [
        f"fun g{case}({params(rest)}) -> ({types}) {{ ret ({values}) }}",
        f"fun f{case}({params(parts)}) -> S32 {USED}",
    ]
    out.expr = f"f{case}({parts[0].expr}, ..g{case}({', '.join(part.expr for part in rest)}))"
    return out


def shape_tuple_spread_last(_case: int, parts: list[Code], _ids: Ids) -> Code:
    out = joined(parts)
    rest = ", ".join(part.expr for part in parts[1:]) + ("," if len(parts) == 2 else "")
    out.expr, out.type, out.used = f"({parts[0].expr}, ..({rest}))", "built", "after"
    return out


def borrowed(case: int, built: Code, type_: str) -> Code:
    built.top.append(f"fun f{case}(x: &{type_}) -> S32 {USED}")
    built.expr, built.type, built.used = f"f{case}(&{built.expr})", "S32", "taker"
    return built


def shape_borrowed_tuple(case: int, parts: list[Code], ids: Ids) -> Code:
    return borrowed(case, shape_tuple(case, parts, ids), f"Tup[{', '.join(part.type for part in parts)}]")


def shape_borrowed_array(case: int, parts: list[Code], ids: Ids) -> Code:
    return borrowed(case, shape_array(case, parts, ids), f"std::array::Arr[Noisy, {len(parts)}_uz]")


def shape_borrowed_object(case: int, parts: list[Code], ids: Ids) -> Code:
    return borrowed(case, shape_object(case, parts, ids), f"C{case}")


def shape_discarded_tuple(case: int, parts: list[Code], ids: Ids) -> Code:
    out = shape_tuple(case, parts, ids)
    out.statement, out.used = True, "nowhere"
    return out


def shape_object_with_drop(case: int, parts: list[Code], ids: Ids) -> Code:
    out = shape_object(case, parts, ids)
    out.top.append(f"sup C{case} ext std::ops::drop::Drop {{\nfun drop(self) -> Void {{ let n = self.x0 }}\n}}")
    return out


def shape_binary(_case: int, parts: list[Code], _ids: Ids) -> Code:
    out = joined(parts)
    out.expr = f"{parts[0].expr} + {parts[1].expr}"
    out.type = "Noisy"
    return out


def shape_destructure(_case: int, parts: list[Code], _ids: Ids) -> Code:
    out = joined(parts)
    names = ", ".join(f"x{i}" for i in range(len(parts)))
    out.expr = f"let ({names}) = ({', '.join(part.expr for part in parts)})"
    out.statement, out.used = True, "after"
    return out


def shape_assign_target(_case: int, parts: list[Code], _ids: Ids) -> Code:
    """The last part is worked out to reach the last target, after every value: "t, v[mut at(o?)]@ = a, 5"."""
    out = joined(parts)
    values = parts[:-1]
    out.setup.append("let mut v = Vec[S32]::from(&[1, 2])")
    out.setup += [f"let mut t{i}: {part.type}" for i, part in enumerate(values)]
    targets = ", ".join(f"t{i}" for i in range(len(values)))
    out.expr = f"{targets}, v[mut at({parts[-1].expr})]@ = {', '.join(part.expr for part in values)}, 5"
    out.statement, out.used = True, "after"
    return out


SHAPES: dict[str, Shape] = {
    name.removeprefix("shape_"): make for name, make in list(globals().items()) if name.startswith("shape_")
}
TAKES_BORROWS = {"call", "call_named", "method", "closure"}
# Every part a "Noisy", the one that may leave included.
ALL_NOISY = {"array", "borrowed_array", "binary"}
# The part that may leave is the last.
STOP_LAST = {"spread", "assign_target"}
PLACES = ("plain", "loop", "branch", "inside")

# -- Cases ------------------------------------------------------------------------------------------------------------


@dataclass(frozen=True)
class Case:
    number: int
    shape: str
    parts: tuple[str, ...]
    stop_at: int
    stop: str
    place: str

    def name(self) -> str:
        parts = list(self.parts)
        parts.insert(self.stop_at, f"<{self.stop}>")
        return f"{self.number}: {self.shape}({', '.join(parts)}) in {self.place}"


# Valid programs the compiler refuses, by shape and stop, left out until it takes them.
KNOWN: set[tuple[str, str]] = set()
STATEMENTS = {"assign", "assign_over", "assign_target", "destructure", "discarded_tuple"}


def allowed(shape: str, part: str, index: int) -> bool:
    if part in BORROWS and shape not in TAKES_BORROWS:
        return False
    if shape in ALL_NOISY and part not in OWNED_NOISY:
        return False
    if shape == "object_with_drop" and index == 0 and part not in OWNED_NOISY:
        return False
    # A literal borrowed as it is built keeps its elements' own types.
    if shape == "borrowed_tuple" and part == "widened":
        return False
    return not (shape == "method" and index == 0 and part not in RECEIVERS)


def all_cases() -> list[Case]:
    """Every shape with every part and every stop, the part before the stop and after it. The part beside it and the
    place are drawn, always the same way, so each pair of those meets many times."""
    rng = random.Random(94)
    out: list[Case] = []
    for shape, part, stop, after in itertools.product(SHAPES, PARTS, STOPS, (False, True)):
        index = 1 if after else 0
        if not allowed(shape, part, index) or (after and shape in STOP_LAST) or (shape == "binary" and after):
            continue
        if (shape, stop) in KNOWN:
            continue
        first = [other for other in PARTS if allowed(shape, other, 0)]
        rest = [other for other in PARTS if allowed(shape, other, 1)]
        if after:
            parts, stop_at = (rng.choice(first), part), 1
        elif shape == "binary" or rng.random() < 0.5:
            parts, stop_at = (part,), 1
        else:
            parts, stop_at = (part, rng.choice(rest)), 2
        places = [place for place in PLACES if place != "inside" or shape not in STATEMENTS]
        place = "loop" if stop in IN_LOOP else rng.choice(places)
        out.append(Case(len(out) + 1, shape, parts, stop_at, stop, place))
    return out


def indent(lines: list[str]) -> str:
    out, depth = [], 0
    for line in "\n".join(lines).split("\n"):
        depth -= line.startswith("}")
        out.append("    " * depth + line)
        depth += line.count("{") - line.count("}") + line.startswith("}")
    return "\n".join(out)


def write_case(case: Case) -> tuple[str, list[str], dict[str, dict]]:
    """The case's functions, the lines of "main" that run it, and what is expected of each run."""
    ids = Ids()
    looped = case.place == "loop"
    parts = [PARTS[name](ids) for name in case.parts]

    # The part that may leave: an "S32", or in an array a value made from one.
    worth, own = ids(), ids()
    # Left on the second time round a loop, but for a "skip", which goes on to it.
    when = "stop" if not looped else f"stop and i == {1 if case.stop == 'skip' else 2}"
    stop = Code(STOPS[case.stop].format(n=worth, own=own, when=when), "S32")
    begun = [f"make {own}"] if case.stop == "ret" else []
    stop.events += begun
    if case.stop == "never":
        stop.events.append(f"step {worth}")
    if case.shape in ALL_NOISY:
        stop.expr, stop.type = f"make({stop.expr})", "Noisy"
        stop.events.append(f"make {worth}")
        stop.alive.append(worth)
    parts.insert(case.stop_at, stop)
    reached = [event for part in parts[: case.stop_at] for event in part.events] + begun

    built = SHAPES[case.shape](case.number, parts, ids)
    if case.place == "inside":
        outer = ids()
        built.expr = f"(make({outer}), {built.expr})"
        built.events.insert(0, f"make {outer}")
        reached.insert(0, f"make {outer}")
        built.alive.append(outer)

    body = [*built.setup, built.expr if built.statement else f"let r = {built.expr}"]
    if built.used == "after":
        body.append('println("used")')
    whole = [*built.before, *built.events, *(["used"] if built.used != "nowhere" else [])]
    left = [*built.before, *reached]

    times = 1
    if looped:
        times = 2
        body = ["let mut i = 0", "loop i < 2 {", "i += 1", *body, "}"]
        if case.stop == "exit_exit":
            body = ["loop true {", *body, "exit", "}"]
    elif case.place == "branch":
        body = ["case yes {", *body, "}"]

    runs = {"goes on": whole * times}
    if case.stop == "skip":
        runs["leaves"] = left + whole
    elif case.stop in ("early_return", "gen"):
        runs["leaves"] = left
    elif case.stop not in NEVER_LEAVES:
        runs["leaves"] = whole * (times - 1) + left

    name = f"case{case.number}"
    signature = f"{name}(o: Opt[S32], yes: Bool, stop: Bool)"
    if case.stop == "gen":
        head, tail = f"cor {signature} -> Gen[S32] {{", ["}"]
    else:
        head, tail = f"fun {signature} -> Opt[S32] {{", ["ret None", "}"]
    text = indent([*built.top, head, *body, *tail])

    main: list[str] = []
    for run in runs:
        leaves = run == "leaves"
        main.append(f'println("run {case.number} {run}")')
        args = "None, true, true" if leaves else f"Some(val={worth}), true, false"
        if case.stop == "gen":
            tag = f"{case.number}_{int(leaves)}"
            resumes = 1 if leaves else times + 1
            main += ["case yes {", f"let mut g{tag} = {name}({args})"]
            main += [f"let y{tag}_{k} = g{tag}.res()" for k in range(resumes)]
            main.append("}")
        else:
            main.append(f"{name}({args})")
    expected = {
        f"{case.number} {run}": {"case": case.name(), "events": events, "alive": built.alive}
        for run, events in runs.items()
    }
    return text, main, expected


def emit(out: Path, only: set[int]) -> None:
    out.mkdir(parents=True, exist_ok=True)
    manifest = {}
    cases = [case for case in all_cases() if not only or case.number in only]
    for index, batch in enumerate(itertools.batched(cases, PER_PROGRAM, strict=False)):
        texts, main, expected = [PRELUDE], [], {}
        for case in batch:
            text, lines, runs = write_case(case)
            texts.append(text)
            main += [f"fun run{case.number}(yes: Bool) -> Void {{", *lines, "}"]
            expected |= runs
        texts += [indent(main), indent(["fun main() -> Void {", *(f"run{case.number}(true)" for case in batch), "}"])]
        (out / f"own{index:02}.spp").write_text("\n".join(texts) + "\n")
        manifest[f"own{index:02}"] = expected
    (out / "manifest.json").write_text(json.dumps(manifest, indent=1))
    print(f"{len(cases)} cases, {len(manifest)} programs; left out: {sorted(KNOWN)}")


# -- Judging ----------------------------------------------------------------------------------------------------------


def problems(log: list[str], expected: dict) -> list[str]:
    out = []
    order = [event for event in log if not event.startswith("drop ")]
    if order != expected["events"]:
        out.append(f"ran {order}, not {expected['events']}")
    alive: Counter[int] = Counter()
    for event in log:
        kind, _, number = event.partition(" ")
        if kind == "make":
            alive[int(number)] += 1
        elif kind == "drop":
            alive[int(number)] -= 1
            if alive[int(number)] < 0:
                out.append(f"{number} dropped when not held")
        elif kind == "used":
            out += [f"{i} used after it was dropped" for i in expected["alive"] if alive[i] < 1]
    out += [f"{i} never dropped" for i, count in alive.items() if count > 0]
    return out


def judge(out: Path) -> int:
    manifest = json.loads((out / "manifest.json").read_text())
    failed = 0
    for log_path in sorted(out.glob("*.log")):
        program, mode = log_path.name.removesuffix(".log").split(".")
        status = (out / f"{program}.{mode}.status").read_text().strip()
        log = log_path.read_text(errors="replace")
        if status != "0":
            failed += 1
            tail = "\n        ".join(log.replace("\r", "\n").strip().split("\n")[-12:])
            print(f"FAIL  {program} [{mode}]: {status}\n        {tail}")
            if status == "build-failed":
                continue
        runs: dict[str, list[str]] = {}
        for line in log.split("\n"):
            if line.startswith("run "):
                current = runs.setdefault(line.removeprefix("run "), [])
            elif line and runs:
                current.append(line)
        bad = 0
        for key, expected in manifest[program].items():
            found = problems(runs[key], expected) if key in runs else ["did not run"]
            if found:
                bad += 1
                print(f"FAIL  {expected['case']}, {key.partition(' ')[2]} [{mode}]: {'; '.join(found)}")
        failed += bad
        if not bad and status == "0":
            print(f"ok    {program} [{mode}]: {len(manifest[program])} runs")
    return 1 if failed else 0


def main() -> int:
    match sys.argv[1:]:
        case ["emit", out, *only]:
            emit(Path(out), {int(number) for number in only})
            return 0
        case ["judge", out]:
            return judge(Path(out))
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())

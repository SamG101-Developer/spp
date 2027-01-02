import collections
import re
import sys
from pathlib import Path

# Ratchet on what an ast node holds besides its syntax. Every data member of an ast class that is not a written child
# is listed in ast-state.txt with a code for what it is. A member the list lacks fails, so new analysis state on a node
# is a deliberate, reviewed line; so does a listed member that is gone, so the list only describes the code.
#
#   python3 .tools/ast-state.py          totals per code
#   python3 .tools/ast-state.py --check  compare the headers with the list

HEADERS = Path("headers/spp/asts")
LIST = Path(".tools/ast-state.txt")
CODES = {
    "M": "memory facts (the memory check)",
    "T": "settled types and resolution (analysis)",
    "S": "symbols found or declared (analysis)",
    "L": "lowered trees and flags about them",
    "X": "scopes",
    "G": "guards: has this run yet",
    "U": "told by the parent about its use",
    "D": "declaration and instance records",
    "O": "copies or positions of what was written",
    "N": "type-node resolution",
    "K": "syntax, positions, caches of syntax",
}

# Exported from the ast headers, but no part of a node.
NOT_NODES = re.compile(r"(meta::.*|PackElementCloneGuard|DuplicateGuard|Site|ExitRun|LiteralText|)\.")

CHILD = re.compile(
    r"(lex::Token|ExitRun|LiteralText|Unique<\w+Ast>|Vec<Unique<\w+Ast>>|Shared<\w+Ast>|Vec<Shared<\w+Ast>>)$"
)
CLASS = re.compile(r"SPP_EXP_CLS (?:struct|class)\s+spp::asts::(\w[\w:]*)")
MEMBER = re.compile(r"(.*?)[ *&](\w+)(\s*=.*|\{.*\})?;$")
NOT_DATA = re.compile(r"(using|friend|return|static_assert|template|enum|struct|class|SPP_|use)\b")


def is_data(line: str) -> bool:
    """A one-line member declaration, not a comment or a function (parentheses in types and initialisers aside)."""
    if line.startswith("//") or "operator" in line or "->" in line:
        return False
    bare = re.sub(r"<[^;]*>", "", re.sub(r"\s=\s.*|\{.*", ";", line))
    return line.endswith(";") and "(" not in bare and NOT_DATA.match(line) is None


def members_of(text: str) -> dict[str, bool]:
    """Each "Class.Member" of a node class, and whether it is a plain written child."""
    found = {}
    cls = ""
    in_group = False
    for line in re.sub(r"(SPP_EXP_CLS (?:struct|class))\n\s+", r"\1 ", text).split("\n"):
        if match := CLASS.match(line):
            cls = match[1]
        code = line.strip()
        at_member_level = line.startswith("  ") and not line.startswith("   ")
        if in_group:
            # A nested type is a member only when it declares one ("struct { .. } Source;").
            if at_member_level and code.startswith("}"):
                in_group = False
                if match := re.match(r"\} (\w+)", code):
                    found[f"{cls}.{match[1]}"] = False
        elif at_member_level and re.match(r"struct( \w+)? \{$", code):
            in_group = True
        elif at_member_level and (match := re.match(r"enum .*\} (\w+)", code)):
            found[f"{cls}.{match[1]}"] = False
        elif at_member_level and is_data(code) and (match := MEMBER.match(code)):
            is_child = CHILD.match(match[1].strip()) is not None and not match[2].startswith("_")
            found[f"{cls}.{match[2]}"] = is_child
    return {name: child for name, child in found.items() if NOT_NODES.match(name) is None}


def listed() -> dict[str, str]:
    """The checked-in code of each member."""
    return dict(line.split() for line in LIST.read_text().splitlines())


def main() -> int:
    have: dict[str, bool] = {}
    for path in sorted(HEADERS.rglob("*.ixx")):
        have |= members_of(path.read_text())
    codes = listed()
    if "--check" not in sys.argv:
        totals = collections.Counter(codes.values())
        for code, meaning in CODES.items():
            print(f"{code} {totals[code]:4}  {meaning}")
        print(f"  {len(codes):4}  total")
        return 0

    added = [name for name, is_child in sorted(have.items()) if not is_child and name not in codes]
    problems = [f"{name}: not in {LIST}; keep it off the node, or add it with a code" for name in added]
    problems += [f"{name}: gone from the headers; remove it from {LIST}" for name in codes if name not in have]
    problems += [f"{name}: unknown code {code!r}" for name, code in codes.items() if code not in CODES]
    if list(codes) != sorted(codes):
        problems.append(f"{LIST} is not sorted")
    print("\n".join(problems), file=sys.stderr, end="\n" if problems else "")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())

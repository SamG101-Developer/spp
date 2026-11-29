#!/usr/bin/env python3
"""MSVC does not show a module implementation unit the using-declarations its interface's use(...) lines make
(Developer Community 11179619), so a .cpp naming one of them bare needs its own use_alias. GCC and clang see them, so
a missing one otherwise only fails the Windows MSVC lane (.triages/notes/ci/msvc-interface-names-not-inherited.md)."""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

USE = re.compile(r"^\s*use\(\s*([\w:]+)\s*,\s*(?:\([^)]*\)\s*)?(?:struct|class|enum\s+class|enum|union)?\s*(\w+)", re.M)
USE_ALIAS = re.compile(r"^\s*use_alias\(\s*([\w:]+)\s*,\s*(\w+)\s*\)", re.M)
USE_COMMON = re.compile(r"^\s*use_common(?:_templated)?\(\s*(\w+)\s*\)", re.M)
COMMON = (
    ("spp::analyse::scopes", "ScopeManager"),
    ("spp::asts::meta", "CompilerMetaData"),
    ("spp::codegen", "LlvmCtx"),
)
USING_NAME = re.compile(r"\busing\s+(?:::)?(?:[\w]+::)+(\w+)\s*;")
USING_NS = re.compile(r"\busing\s+namespace\s+(?:::)?([\w:]+)\s*;")
OPENED_NS = re.compile(r"^\s*(?:export\s+)?namespace\s+([\w:]+)\s*\{", re.M)
QUALIFIED_DEF = re.compile(r"^(?:auto\s+|[\w:<>*&]+\s+)?((?:\w+(?:<[^<>]*>)?::)+)~?\w+\s*\(", re.M)
ALLOW = "allow(impl-unit-alias)"


def brought_in(text: str) -> dict[str, str]:
    """Each name an interface's use(...) / use_alias / use_common lines declare, with its namespace."""
    names = {name: ns for ns, name in USE.findall(text) + USE_ALIAS.findall(text)}
    for ast in USE_COMMON.findall(text):
        names.update({name: ns for ns, name in COMMON})
        names[ast] = "spp::asts"
    return names


def code_of(text: str) -> str:
    """The text with comments and string literals blanked, keeping line breaks so line numbers hold."""
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    return re.sub(r'"(?:\\.|[^"\\\n])*"', '""', text)


def own_namespaces(code: str) -> set[str]:
    """The namespaces lookup in the file reaches: each one it opens, and each one a qualified definition is in."""
    out = set(OPENED_NS.findall(code))
    for prefix in QUALIFIED_DEF.findall(code):
        parts = re.sub(r"<[^<>]*>", "", prefix).rstrip(":").split("::")
        out.update("::".join(parts[:i]) for i in range(1, len(parts) + 1))
    return out


def encloses(ns: str, own: set[str]) -> bool:
    return any(o == ns or o.startswith(ns + "::") for o in own)


def check(cpp: Path) -> list[str]:
    try:
        rel = cpp.resolve().relative_to(ROOT / "sources")
    except ValueError:
        return []
    ixx = ROOT / "headers" / rel.with_suffix(".ixx")
    if not ixx.exists():
        return []
    raw = cpp.read_text(encoding="utf-8", errors="replace")
    code = code_of(raw)
    have = set(brought_in(code)) | set(USING_NAME.findall(code))
    using_ns = set(USING_NS.findall(code))
    own = own_namespaces(code)
    raw_lines = raw.split("\n")

    findings = []
    for name, ns in sorted(brought_in(ixx.read_text(encoding="utf-8", errors="replace")).items()):
        if name in have or ns in using_ns or encloses(ns, own):
            continue
        for n, line in enumerate(code.split("\n"), start=1):
            if line.lstrip().startswith(("#", "import ", "export module", "module ")):
                continue
            if re.search(rf"(?<![\w:.>]){re.escape(name)}\b", line) and ALLOW not in raw_lines[n - 1]:
                findings.append(f"{cpp.relative_to(ROOT).as_posix()}:{n}: {name} needs use_alias({ns}, {name});")
                break
    return findings


def main(argv: list[str]) -> int:
    paths = set()
    for arg in argv[1:]:
        path = (ROOT / arg) if not Path(arg).is_absolute() else Path(arg)
        if path.suffix == ".ixx":
            path = ROOT / "sources" / path.resolve().relative_to(ROOT / "headers").with_suffix(".cpp")
        if path.suffix == ".cpp" and path.exists():
            paths.add(path)

    findings = [f for path in sorted(paths) for f in check(path)]
    for finding in findings:
        print(finding)
    if not findings:
        return 0
    print(
        "\nMSVC does not show an implementation unit its interface's use(...) names (Developer Community 11179619):"
        "\nadd each use_alias under the file's MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL block. A line that"
        f"\ngenuinely needs none is exempted with // {ALLOW}: <reason>"
    )
    return 1


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))

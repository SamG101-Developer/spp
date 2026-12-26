#!/usr/bin/env python3
"""What MSVC does not let a module implementation unit see, though GCC and clang do, so a slip otherwise only fails the
Windows MSVC lanes:
- the using-declarations its interface's use(...) lines make (Developer Community 11179619): a .cpp naming one bare
  needs its own use_alias (.triages/notes/ci/msvc-interface-names-not-inherited.md);
- a type another module defines, reached through a member ("postfix->Op->As<..>()"): its module has to be imported,
  where GCC and clang reach it through the imports (.triages/notes/toolchain/msvc-needs-member-type-imported.md)."""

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

# A member reached through a value whose type another module defines, and that module: one the file, its interface,
# or the module itself has to import. The AST cast idiom ("->Op->As<"), so another library's "Op" is not caught, a
# field read through the analysis metadata ("meta->CompTimeResult"), and a symbol's type name ("FqName()->ToString()",
# an alias's "->Written->").
MEMBER_MODULES = (
    (re.compile(r"(?:->|\.)Op->(?:As|To)<"), "spp.asts.postfix_expression_operator_ast"),
    (re.compile(r"(?:->|\.)Var->(?:As|To)<"), "spp.asts.local_variable_ast"),
    (re.compile(r"(?<![\w.>])meta->\w"), "spp.asts.meta.compiler_meta_data"),
    (re.compile(r"(?:FqName\(\)|->Written)->\w"), "spp.asts.type_ast"),
    (re.compile(r"(?<!\w)annotation(?:\.|->)Name->\w"), "spp.asts.expression_ast"),
)
IMPORT = re.compile(r"^\s*(?:export\s+)?import\s+([\w.]+)\s*;", re.M)
MODULE = re.compile(r"^\s*export\s+module\s+([\w.]+)\s*;", re.M)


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


def check_member_modules(cpp: Path, raw: str, code: str, interface: str) -> list[str]:
    """Each member call whose type's module neither the file nor its interface imports, nor the file is."""
    reachable = set(IMPORT.findall(code)) | set(IMPORT.findall(interface)) | set(MODULE.findall(interface))
    raw_lines = raw.split("\n")
    findings = []
    for pattern, module in MEMBER_MODULES:
        if module in reachable:
            continue
        for n, line in enumerate(code.split("\n"), start=1):
            if pattern.search(line) and ALLOW not in raw_lines[n - 1]:
                findings.append(f"{cpp.relative_to(ROOT).as_posix()}:{n}: needs import {module};")
                break
    return findings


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
    interface = ixx.read_text(encoding="utf-8", errors="replace")
    have = set(brought_in(code)) | set(USING_NAME.findall(code))
    using_ns = set(USING_NS.findall(code))
    own = own_namespaces(code)
    raw_lines = raw.split("\n")

    findings = check_member_modules(cpp, raw, code, interface)
    for name, ns in sorted(brought_in(interface).items()):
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
        "\nMSVC does not show an implementation unit its interface's use(...) names (Developer Community 11179619),"
        "\nnor a member's type its imports only reach indirectly: add each use_alias under the file's"
        "\nMSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL block, and each import. A line that genuinely needs neither is"
        f"\nexempted with // {ALLOW}: <reason>"
    )
    return 1


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))

#!/usr/bin/env python3
"""The fuzz targets' seed corpus and dictionary, made fresh from the tree so neither drifts from it.

  seeds.py <out-dir> [std-dir]

Writes <out-dir>/seed/<sha1>.spp: every .spp under tests/ (std's too, from std-dir, default the test fixture's clone,
skipped if absent) and every R"(...)" snippet in the gtests. Writes <out-dir>/spp.dict: each spelling in
TokToString (headers/spp/lex/tokens.ixx), in libFuzzer's dictionary format.
"""

import hashlib
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SNIPPET = re.compile(r'R"\((.*?)\)"', re.DOTALL)
SPELLING = re.compile(r'case SppTokenType::\w+: return "((?:[^"\\]|\\.)+)";')


def seeds(std_dir: pathlib.Path) -> list[bytes]:
    found = [p.read_bytes() for p in (ROOT / "tests").rglob("*.spp") if "test_outputs" not in p.parts]
    if std_dir.is_dir():
        found += [p.read_bytes() for p in std_dir.rglob("*.spp")]
    else:
        print(f"seeds.py: no std at {std_dir}, its sources are left out", file=sys.stderr)
    for test in (ROOT / "tests" / "compiler").glob("*.cpp"):
        found += [s.encode() for s in SNIPPET.findall(test.read_text(encoding="utf-8"))]
    return found


def dictionary() -> list[str]:
    tokens = (ROOT / "headers" / "spp" / "lex" / "tokens.ixx").read_text(encoding="utf-8")
    spellings = dict.fromkeys(s.encode().decode("unicode_escape") for s in SPELLING.findall(tokens))
    escape = {'"': '\\"', "\\": "\\\\", "\n": "\\x0A"}
    return ['"' + "".join(escape.get(c, c) for c in s) + '"' for s in spellings]


def main() -> None:
    out = pathlib.Path(sys.argv[1])
    std_dir = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "tests" / "test_outputs" / "vcs" / "std"
    (out / "seed").mkdir(parents=True, exist_ok=True)
    written = 0
    for seed in seeds(std_dir):
        path = out / "seed" / f"{hashlib.sha1(seed).hexdigest()}.spp"
        if not path.exists():
            path.write_bytes(seed)
            written += 1
    entries = dictionary()
    (out / "spp.dict").write_text("\n".join(entries) + "\n", encoding="utf-8")
    print(f"seeds.py: {written} new seeds, {len(entries)} dictionary entries")


if __name__ == "__main__":
    main()

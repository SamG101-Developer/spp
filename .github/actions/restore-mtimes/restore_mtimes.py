#!/usr/bin/env python3
"""Make Ninja rebuild exactly what a restored build tree was not built from.

`actions/checkout` writes every file with the same brand-new mtime, so Ninja sees a restored tree as entirely stale.
The tree holds a manifest of the sources of its last good build, each with its blob hash: a file that matches is dated
long ago, so older than its objects, and any other keeps its new mtime. Dates from the history would not do: a commit
made on a branch before the cached tree was built elsewhere looks older than objects that never saw it.

`record` writes the manifest, after a successful build only, so what a failed one left unbuilt is built next time. A
tree without a manifest is rebuilt whole.
"""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

MANIFEST = Path("build/.source-manifest")
LONG_AGO = 946684800  # 2000-01-01


def git(*args: str) -> str:
    return subprocess.run(["git", *args], capture_output=True, text=True, encoding="utf-8", check=True).stdout


def sources() -> dict[str, str]:
    """Each tracked file, with its mode and blob hash."""
    entries = (entry.split("\t", 1) for entry in git("ls-files", "-s", "-z").split("\0") if entry)
    return {path: state for state, path in entries}


def record() -> None:
    lines = (f"{state}\t{path}\0" for path, state in sources().items())
    MANIFEST.write_text("".join(lines), encoding="utf-8", newline="")


def restore() -> None:
    now = sources()
    if not MANIFEST.exists():
        print("no manifest in the build tree; everything is rebuilt")
        return
    recorded = MANIFEST.read_text(encoding="utf-8").split("\0")
    built = {path: state for state, path in (entry.split("\t", 1) for entry in recorded if entry)}
    same = [path for path, state in now.items() if built.get(path) == state]
    for path in same:
        os.utime(path, (LONG_AGO, LONG_AGO))
    print(f"{len(now) - len(same)} of {len(now)} tracked files changed since the build tree was built")


def main(argv: list[str]) -> int:
    os.chdir(git("rev-parse", "--show-toplevel").strip())
    if argv[1:] == ["record"]:
        record()
    else:
        restore()
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))

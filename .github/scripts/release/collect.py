#!/usr/bin/env python3
"""Assemble the release from the tested lanes, then seal it.

    NEEDS='<toJSON(needs)>' collect.py

Every job in NEEDS with an `artifact` output is a lane, its artifact downloaded under bins/<artifact>/. Its label (the
SPP_RELEASE_LABEL CMake gave its build, what `spp self update` downloads), artifact name and digests come from NEEDS,
never from the download. Each lane's binaries are checked by verify-binaries.sh and its spp is packed into
dist/spp-<label>.zip beside LICENSE.md and THIRD-PARTY-NOTICES.txt; then dist/SHA256SUMS is written and published as
the `checksums` output. The zips carry no version, so releases/latest/download/spp-<label>.zip stays one URL.

Each zip entry is named by its file name alone, records Unix permissions (0755 for spp, which unzip and bsdtar
restore), and has one fixed time, so the bytes depend only on the files.
"""

from __future__ import annotations

import hashlib
import json
import os
import re
import secrets
import subprocess
import sys
import zipfile
from pathlib import Path

LABEL = re.compile(r"^[a-z0-9]+(-[a-z0-9]+)*$")
ARTIFACT = re.compile(r"^bin-[a-z0-9.-]+$")
BESIDE = (Path("LICENSE.md"), Path("THIRD-PARTY-NOTICES.txt"))
DIST = Path("dist")
FIXED_TIME = (1980, 1, 1, 0, 0, 0)  # the earliest a zip entry can hold


def fail(message: str) -> None:
    sys.exit(f"::error::{message}")


def lanes(needs: dict) -> list[tuple[str, dict]]:
    """(label, outputs) for every lane; a lane that did not succeed, staged nothing or has a bad label stops it."""
    found: dict[str, dict] = {}
    for job, need in sorted(needs.items()):
        out = need.get("outputs") or {}
        if "artifact" not in out:
            continue
        label = out.get("release-label", "")
        if need.get("result") != "success" or not ARTIFACT.match(out["artifact"]) or not LABEL.match(label):
            fail(f"lane {job} did not stage a labelled build ({need.get('result')}, {out['artifact']!r}, {label!r})")
        if label in found:
            fail(f"two lanes are labelled {label}")
        found[label] = out
    if not found:
        fail("no lanes to collect")
    return sorted(found.items())


def pack(out: Path, files: list[Path]) -> None:
    with zipfile.ZipFile(out, "x") as archive:
        for index, path in enumerate(files):
            info = zipfile.ZipInfo(path.name, date_time=FIXED_TIME)
            info.create_system = 3  # Unix, so the permissions below are read
            info.external_attr = (0o100000 | (0o755 if index == 0 else 0o644)) << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(info, path.read_bytes(), compresslevel=9)
    print(f"packed {out.name}: {', '.join(p.name for p in files)}")


def main() -> None:
    DIST.mkdir(exist_ok=True)
    for label, out in lanes(json.loads(os.environ["NEEDS"])):
        lane = Path("bins") / out["artifact"]
        exe = ".exe" if (lane / "spp.exe").is_file() else ""
        env = os.environ | {
            "BIN_DIR": str(lane),
            "BIN_EXE": exe,
            "SPP_CI_SHA256": out.get("spp-sha256", ""),
            "TESTS_SHA256": out.get("tests-sha256", ""),
        }
        subprocess.run(["bash", ".github/scripts/lib/verify-binaries.sh"], env=env, check=True)
        pack(DIST / f"spp-{label}.zip", [lane / f"spp{exe}", *BESIDE])

    sums = "".join(
        f"{hashlib.sha256(zip_.read_bytes()).hexdigest()}  {zip_.name}\n" for zip_ in sorted(DIST.glob("spp-*.zip"))
    )
    (DIST / "SHA256SUMS").write_text(sums, newline="\n")
    print(sums, end="")

    # A random delimiter, so the content cannot end the output early.
    delim = f"EOF_{secrets.token_hex(16)}"
    with Path(os.environ["GITHUB_OUTPUT"]).open("a", newline="\n") as output:
        output.write(f"checksums<<{delim}\n{sums}{delim}\n")


if __name__ == "__main__":
    main()

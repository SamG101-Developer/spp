---
name: release-versions-semver
description: "VERSION is SemVer 2.0.0 without build metadata or a v; python-semver (CI scripts) and Neargye/semver (spp self update) check and order it; pre-releases are GitHub pre-releases, taken by --pre-release or --version"
updated: 2026-12-26
---

`VERSION` holds a SemVer 2.0.0 version with no build metadata (`+...`) and no `v`: `1.0.0`, `1.0.0-rc.1`. The release
tag adds the `v`. Two libraries check and order it, so nothing parses versions by hand:

- **CI scripts:** python-semver's `pysemver` CLI, from `pyproject.toml`'s `release` dependency group, through
  `.github/scripts/lib/version.sh` (`semver_setup` first, then `is_version`, `is_prerelease`, `newer`). The `+`/`-`
  globs there are exact only after `pysemver check` passed. Used by `check-version.sh` (PR gate) and
  `resolve-version.sh` (release gate, which also outputs `prerelease`).
- **`spp self update`:** Neargye/semver via `headers/wrappers/semver.ixx`, in `cli_self.cpp`
  (`ParseReleaseVersion`/`ReleaseVersion`); `static_assert`s make a bad `VERSION` a build error.

A pre-release is published with `--prerelease` (`publish.sh`), so GitHub's `releases/latest`, which a plain
`spp self update` follows, stays on the newest stable release. `spp self update --pre-release` takes the highest
version in `<repo>/releases.atom` (the 10 most recent releases, pre-releases included; no API, no rate limit), and
`--version <v>` any named one, a pre-release too (decided 2026-12-13: `--version` needs no `--pre-release`; the two
exclude each other). `tests/codegen/check-self.sh`'s mock server models both, `releases.atom` included.

**Why:** `sort -V` ordered `1.0.0` before `1.0.0-alpha`, and the old C++ parser rejected any suffix, so a pre-release
`VERSION` failed the PR gate, skipped the release and broke self-update. Build metadata is refused because it has no
precedence: two tags could name one version.

**How to apply:** never compare versions with `sort -V`, string order or a regex; use `version.sh`'s helpers or the
`semver` module. A pre-release changelog entry is `changelog/<v>.md` like any other. The `semver` pin is
upstream at `ec739f95` or later: older commits ICE GCC 17 trunk builds that predate the PR 127395 fix
(\[[gcc17-braced-scalar-constexpr-ice]\]).

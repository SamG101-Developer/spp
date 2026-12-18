# Where the release version and its notes live, and what a version looks like: SemVer 2.0.0 without build metadata,
# checked and ordered by python-semver (pyproject.toml's release group).
# shellcheck shell=bash

VERSION_FILE=VERSION
# shellcheck disable=SC2034  # read by the scripts that source this
CHANGELOG_DIR=changelog

# semver_setup: install the release group; run first, so a uv failure is not read as a bad version. Inexact, so a
# local .venv keeps its other packages.
semver_setup() {
  uv sync --locked --inexact --only-group release --quiet
}

# pysemver <args>: python-semver's CLI, from the environment semver_setup made.
pysemver() {
  uv run --no-sync pysemver "$@"
}

# is_version <text>: SemVer 2.0.0 without build metadata. Once valid, a "+" can only start build metadata.
is_version() {
  pysemver check "$1" 2> /dev/null && [[ "$1" != *+* ]]
}

# is_prerelease <version>: whether a version is_version accepted has a pre-release part. Without build metadata, a "-"
# can only start one.
is_prerelease() {
  [[ "$1" == *-* ]]
}

# newer <a> <b>: true when version a has higher precedence than version b.
newer() {
  [ "$(pysemver compare "$1" "$2")" = 1 ]
}

# read_version [file]: the file's version with its whitespace gone.
read_version() {
  tr -d '[:space:]' < "${1:-$VERSION_FILE}"
}

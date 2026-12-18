#!/usr/bin/env bash
# Decide whether this master commit is a release. The tag is the
# record of what has been published, not the diff: a re-run of the
# same push lands on an existing tag and must not build a second
# set of binaries for it.
set -euo pipefail
source .github/scripts/lib/version.sh

emit() {
  {
    echo "release=$1"
    echo "version=${2:-}"
  } >> "${GITHUB_OUTPUT:-/dev/null}"
  echo "$3"
  exit 0
}

[ -f "$VERSION_FILE" ] || emit false "" "no ${VERSION_FILE}; nothing to release"
version="$(read_version)"

if ! semver_setup; then
  echo "::error::could not install python-semver (pyproject.toml's release group)"
  exit 1
fi

# The PR gate rejects both, so reaching them means a direct push to
# master. Skip rather than fail: a red release job on master is
# noise nobody can fix by re-running it.
is_version "$version" \
  || emit false "" "${VERSION_FILE} contains '${version}', which is not a SemVer 2.0.0 version without build metadata; not releasing"
[ -f "${CHANGELOG_DIR}/${version}.md" ] \
  || emit false "" "${CHANGELOG_DIR}/${version}.md is missing; not releasing ${version}"

if gh release view "v${version}" >/dev/null 2>&1; then
  emit false "$version" "v${version} is already released"
fi

# gh release create attaches to an existing tag and ignores
# --target, so a stray v<version> on another commit would ship
# these binaries under that commit's tag and source archive.
# A missing tag is an API error, which prints its own JSON:
# only a successful lookup names a commit.
if tagged="$(gh api "repos/${GH_REPO}/commits/v${version}" --jq .sha 2> /dev/null)" \
  && [ "$tagged" != "$GITHUB_SHA" ]; then
  echo "::error::tag v${version} already exists at ${tagged}, not this commit ${GITHUB_SHA}; delete it or bump ${VERSION_FILE}"
  exit 1
fi

# publish.sh marks a pre-release as one, so releases/latest (what a plain
# "spp self update" installs) stays on the newest stable release.
prerelease=false
is_prerelease "$version" && prerelease=true
echo "prerelease=${prerelease}" >> "${GITHUB_OUTPUT:-/dev/null}"
emit true "$version" "releasing S++ ${version}"

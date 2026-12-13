# Changelog

One file per released version, named `<version>.md`, matching the version in the repository-root `VERSION` file.

A version is [SemVer 2.0.0](https://semver.org) without build metadata: `1.0.0`, or a pre-release such as
`1.0.0-alpha` or `1.0.0-rc.1`. No `+...` suffix and no leading `v` (the release tag adds the `v`). Versions are checked
and ordered by python-semver, from `pyproject.toml`'s `release` group, so `1.0.0-rc.1` comes before `1.0.0`. A
pre-release is published as a GitHub pre-release, so it never becomes the latest release that `spp self update`
installs.

A pull request that changes compiler code must bump `VERSION` and add the matching entry here; the "Version & Changelog"
job on the PR enforces both. The file's contents become the body of the GitHub release that the post-merge pipeline
publishes.

AI can be used to generate the changelogs, make sure it reads all commits made to the PR.

---
name: release-from-master-only
description: "Releases cut only from master: release-gate checks the ref, a v<version> tag on another commit fails, attest/publish run in the `release` environment"
updated: 2026-12-08
---

`post_merge.yaml`'s `release-gate` runs only for `refs/heads/master` (a `workflow_dispatch` runs on whatever ref it
names), `resolve-version.sh` fails when `v<version>` already exists on a commit other than `GITHUB_SHA` (`gh release
create` attaches to an existing tag and ignores `--target`), and `attest-release` and `publish-release` run in the
`release` environment. The release summary tells users to verify with `gh attestation verify <file> --repo <repo>
--source-ref refs/heads/master`.

**Why:** the CI security review (2026-12-08): a dispatch from an unreviewed branch would build, attest and publish
`v<VERSION>` with provenance `--repo` alone accepts, and a stray tag would ship binaries under another commit's source.

**How to apply:** two parts are repository settings the YAML cannot enforce: the `release` environment needs a
deployment-branch policy of `master` only (GitHub creates the environment unprotected on its first use), and a tag
ruleset should protect `v*`. The `resolve-version.sh` tag lookup trusts only a successful `gh api` call: on a missing
tag the API prints its error JSON on stdout.

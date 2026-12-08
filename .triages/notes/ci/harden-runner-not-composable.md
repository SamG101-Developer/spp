---
name: harden-runner-not-composable
description: "Don't hoist the repeated harden-runner blocks into a composite action - it declares a `pre:` entrypoint; allow-lists are named env sets, copies checked equal"
updated: 2026-12-08
---

The ~10 copies of the `step-security/harden-runner` step (with its identical 5-endpoint `allowed-endpoints` list) in
`.github/workflows` are the biggest remaining duplication in the pipeline, and wrapping them in a composite action is
the obvious cleanup. Verified 2026-09-18: harden-runner's `action.yml` declares `pre: dist/pre/index.js`, and that is
where the agent installs itself. Nested **post** steps do run inside a composite action (setup-toolchain relies on
`actions/cache`'s post-step save), but nested **pre** steps are not confirmed to, and a silently skipped `pre` would
leave the egress policy unenforced while every job still went green.

**Why:** the failure mode is a security control quietly doing nothing, not a red build - nothing would surface it.

**How to apply:** leave the blocks inline until someone confirms nested `pre:` steps run, or StepSecurity documents
composite use. Related: [[gha-parallel-steps-limits]].

**Allow-lists (2026-12-08):** the block-policy `allowed-endpoints` name sets, never hosts:
`${{ env.SPP_CI_EGRESS_GITHUB }}`, defined once per workflow in its top-level `env:`. `check-workflows.py` fails on a
literal host in a block list, a set the file does not define, and a set whose copies differ between workflows. Each
file holds its own copy because harden-runner runs before the checkout and `with:` reads expressions, not files (as
[[runner-labels-are-literals]]); a manifest table was tried and dropped, since the named copies can be checked against
each other. A new endpoint goes into every copy of its set.

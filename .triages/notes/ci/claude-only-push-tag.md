---
name: claude-only-push-tag
description: "[claude-only] in a PR's head commit skips every pr.yaml job but the Claude review, and fails CI Success"
updated: 2026-12-12
---

A push whose **head** commit message contains `[claude-only]` runs only `Detect Code Changes` and `Claude Review` in
`pr.yaml`. `classify-changes.py` emits `claude_only=true` and every gate false, `lint` and `docs` (the only ungated jobs)
check `claude_only`, and `CI Success` fails on purpose so the untested head cannot merge. The tag is honoured only when
the caller sets `SPP_CI_CLAUDE_ONLY_TAG` (pr.yaml, `pull_request` events), never post-merge.

**Why:** `[skip ci]` suppresses every `pull_request` workflow, the review included, so a review-only run has to be
`pr.yaml` skipping itself. A skipped job counts as a pass, so without the failing step `CI Success` would go green on code
nothing built. A squash-merge message can carry the tag from the PR's commits, hence the opt-in env var.

**How to apply:**
- A new ungated job in `pr.yaml` (one with no `needs.changes` gate) needs `if: needs.changes.outputs.claude_only !=
  'true'`, or it runs on claude-only pushes.
- To get CI back, push a commit without the tag; a tag on an earlier commit of the same push is ignored.

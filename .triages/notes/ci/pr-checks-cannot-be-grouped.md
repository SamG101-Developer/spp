---
name: pr-checks-cannot-be-grouped
description: "GitHub's PR merge box can't group or hide check runs by workflow or matrix; only group-by-status; every shard is a listed check"
updated: 2026-12-13
---

Every matrix cell (each gtest shard) is its own check run in the PR's checks list, and reusable-workflow nesting does
not fold them. Searched 2026-12-13: the merge box's only option is the settings gear's "Group by status" (default,
failing first) or "No grouping" (changelog 2025-04-03); the 2026-11-19 PR overview preview changes no grouping.
`parallel:` steps cannot fold shards either, as they share one runner ([[gha-parallel-steps-limits]]); larger runners
need a Team/Enterprise plan; moving shards to a `workflow_run` workflow hides them but runs PR-built binaries with a
write token.

**Why:** the long checks list is the cost of sharding against the runner budget ([[runner-concurrency-and-cell-times]]).

**How to apply:** don't cut shards for tidiness; keep `CI Success` the one required check and make it the readable
summary. Re-check the GitHub changelog before assuming this still holds.

---
name: ccache-action-key-quirks
description: "hendrikmuhs/ccache-action before v1.2.27: append-timestamp:false still appends a dash; cache keys end in an ISO timestamp (3 dash segments)"
updated: 2026-12-26
---

CI's compiler cache is hendrikmuhs/ccache-action (setup-toolchain, since 2026-10-21), with `install: "no"` over a pinned binary ([[ccache-stale-clang-modules]]).

- `append-timestamp: false` is broken up to v1.2.26 (fixed in v1.2.27, 2026-12-04): restore.ts tests the input as a string, so "false" is truthy and a trailing `-` is appended to the key anyway. Keep the default (timestamp) and give no sha in the key.
- Saved keys are `<ccache|sccache>-<key>-<ISO date>`; the date splits into 3 dash segments, so prune-caches.sh groups `ccache-`/`sccache-` with `:3`.
- Default cache dir is `$GITHUB_WORKSPACE/.ccache` (inside the checkout); compiler-cache.sh exports CCACHE_DIR/SCCACHE_DIR under RUNNER_TEMP first.

**How to apply:** switch to `append-timestamp: false` only with v1.2.27 or later pinned, and keep the prune segment count in step with the key shape. See `ci-pipeline-refactor-plan`.

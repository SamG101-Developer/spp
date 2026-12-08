---
name: workflow-steps-call-scripts
description: "A workflow or action run: step is one command, normally `bash .github/scripts/...`; loops, branches and sourced libs go in a script"
updated: 2026-12-08
---

A `run:` step in `.github/workflows` or `.github/actions` calls a script (`bash .github/scripts/<area>/<name>.sh`, with
its inputs through `env:`) or runs one plain command. Loops, conditionals, `source`d libraries and multi-step logic
live in the script, not inline in the YAML. Data a step works through can stay in the YAML beside the matrix it
belongs with, handed over in `env:` (the cross `emit-only` job's `TARGETS` table).

**Why:** the maintainer prefers it (2026-12-08): scripts get shellcheck and shfmt, run locally, and keep the YAML to
wiring. Inline logic added during the ci-simplify series was moved out (`cross-emit-only.sh`, `bench/run.sh`).

**How to apply:** the exception is a job with no checkout, which has no scripts to call (`ci-success` in `pr.yaml`).
Since ci-simplify 2.13 (2026-12-08), `ci-success` is the only multi-line `run:` in `.github`.

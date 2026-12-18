---
name: advisory-failures-read-green
description: "A continue-on-error step or job that fails shows success everywhere (checks, job, API step conclusion); only its log says so; codegen checks hid check-self's break for days"
updated: 2026-12-13
---

An advisory suite (`continue-on-error`, at step level when it shares the extras cell, job level when alone:
`plan-tests.sh`'s advisory flag, `_test.yaml`) that fails leaves the step, the job, the PR checks and
`gh api .../actions/jobs/<id>`'s step `conclusion` all reading `success`. The failure exists only in the log:
`tests/codegen/run.sh` ends with `failed: <checks>` and `##[error]Process completed with exit code 1`. The codegen
checks are advisory on every lane and off in nightly (`codegen: false`), so `check-self` failed silently from #168
(which folded `pack.py` into `collect.py` but left `check-self.sh:81` calling it) until found locally and fixed on 2026-12-13 (it now imports `collect.py`'s `pack`);
`check-debug-formatters` was failing beside it. Old runs are pruned by nightly's "Prune Old Workflow Runs" job, so
history before the last few days is gone.

**Why:** a green PR does not mean the advisory suites pass; a break in one stays invisible until someone reads a log.

**How to apply:** to check an advisory suite on a run, read the log, not the status:
`gh api repos/<owner>/<repo>/actions/jobs/<job id>/logs | grep -E "failed: |FAIL  "` (`gh run view --log` printed
nothing for a job here). Before relying on a codegen check, run it locally (`tests/codegen/run.sh <build>/spp <name>`).

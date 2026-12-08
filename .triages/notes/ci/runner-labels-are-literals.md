---
name: runner-labels-are-literals
description: "runs-on can't read the manifest, so runner labels are literals in each workflow; [runner] is the allow-list check-workflows.py enforces"
updated: 2026-12-08
---

Workflows spell runner labels (`ubuntu-26.04`, `xcode-27`, ...) as literals in `runs-on:` and in the `os:` inputs of
`_lane.yaml`/`_build.yaml` (~60 places). `[runner]` in `.github/dependencies.toml` is not their source: it is the
allow-list. `check-workflows.py` (the `workflow-policy` pre-commit hook, so also the Lint job) fails on any label in a
workflow or action that is not in `[runner]`, and `pins.py check` rejects floating labels (`-latest`).

**Why:** `runs-on` is evaluated before the job starts and can read only `github`, `inputs`, `matrix`, `needs`, `vars`
and `strategy`: not `env`, and not a file. Feeding it from the manifest would need every job to `needs:` a job that
outputs the labels (`fromJSON(needs.changes.outputs.runners).linux`), which adds edges to the graph, leaves
`changes` and the jobs without needs literal anyway, and stops actionlint checking labels. Repository `vars` are not
versioned, so a PR could not move a label atomically.

**How to apply:** to move an image, change `[runner]` first; every old literal then fails the check, so the rest is a
search and replace across `.github/workflows` and `.github/actions` (and `actionlint.yaml`'s `self-hosted-runner`
labels, see [[macos-27-image-is-xcode-27]]). The check's `IMAGE_IN_TEXT` regex must match every label family that
`pins.py`'s `IMAGE` accepts; it missed `xcode-` until ci-simplify 0.8.

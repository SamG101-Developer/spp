---
name: macos-27-image-is-xcode-27
description: "GitHub's macOS 27 runner is labelled xcode-27, not macos-27; tried 2026-12-08 and reverted (2x slower tests); pins.py accepts xcode-"
updated: 2026-12-08
---

GitHub publishes macOS 27 only under the `xcode-27` label (arm64; `xcode-27-xlarge` is paid): its readme is
`images/macos/xcode-27-arm64-Readme.md`, with Xcode 27.0, 27.1 (default) and 27.2. There is no `macos-27`, and
`macos-latest` was still macOS 26 on 2026-12-08. CI moved to it that day: `[runner] macos`, the `os:` of the macOS
lanes in `pr.yaml` and `post_merge.yaml`, `[pin.xcode] developer-dir-xcode-27`, and `[floor] macos` 27.0 (brew's
bottles are built for the runner's macOS, see [[macos-llvm-has-no-rtti]]).

**Reverted the same day:** on `xcode-27` the gtest shards ran 2.0x slower than on `macos-26` (same tests, same
3-vCPU virtual M1; see [[runner-concurrency-and-cell-times]]), past the cell timeout, so the lanes, `[runner] macos`,
`[pin.xcode]` (back to `developer-dir-macos-26`, Xcode 26.6) and `[floor] macos` (26.0) went back to macos-26. pins.py
still accepts `xcode-`. Retry on a later xcode-27 image and compare the per-test median first.

**Why:** a search for `macos-27` finds nothing, and `pins.py check` rejected any image not named `ubuntu-`, `macos-` or
`windows-`.

**How to apply:** when a newer macOS appears, look for its `xcode-N` row in the runner-images README as well as a
`macos-N` one. The `[pin.xcode]` key, `select-xcode-macos.sh`'s variable and `refresh-pins.sh`'s readme URL all
derive from the label, so they follow it unchanged.

**actionlint lags new labels:** v1.7.12 (and its main branch on 2026-12-08) knows neither `ubuntu-26.04`(`-arm`) nor
`xcode-27`, so the pre-commit hook fails `[runner-label]` on any literal `runs-on:`. They are listed under
`self-hosted-runner: labels:` in `.github/actionlint.yaml` (the Ubuntu ones; `xcode-27` came out with the revert);
drop each once actionlint's `rule_runner_label.go` has it.

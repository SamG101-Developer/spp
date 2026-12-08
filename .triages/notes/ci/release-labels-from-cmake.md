---
name: release-labels-from-cmake
description: "A release platform's label is CMake's SPP_RELEASE_LABEL alone: self-update downloads it, and collect-release names each zip from the lane's build output"
updated: 2026-12-08
---

Each release platform has a label: `linux-x64`, `linux-arm64`, `macos-arm64`, `windows-x64`. `CMakeLists.txt` maps the
build's system name and processor to it as `SPP_RELEASE_LABEL`, in the generated `spp/version.hpp`, which `spp self
update` (`sources/spp/cli_self.cpp`) downloads as `spp-<label>.zip`. Since 2026-12-08 the release takes the same
value: `stage-binaries.sh` reads it out of `build/generated/spp/version.hpp` and publishes it as the `release-label`
output (`compile` → `_build` → `_lane`), and `collect-release` downloads every `bin-*` artifact of the run and runs
`collect.py` over `toJSON(needs)`, naming each lane's zip by its label. Before, the four labels were also typed
into `post_merge.yaml`'s collect steps, and nothing checked the two lists agreed.

**Why:** a label CMake gives that no release publishes makes every update of that build fail on a missing zip; a
published platform CMake does not map leaves its users unable to update.

**How to apply:** adding a release platform is a CMake mapping plus a lane in `collect-release`'s `needs`; nothing
else names labels except `check-self.sh`, which derives its label from `uname` the same way for Linux and macOS.
`collect.py` takes label, artifact name and digests from `needs`, never from the download, and fails on a lane
that did not succeed, has no label, or shares one. Related: [[third-party-notices]].

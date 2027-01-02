#!/usr/bin/env bash
# Check that S++ and C agree on calls between them for a target
# (tests/codegen/check-ffi-abi.sh), with its cross gcc, under
# what runs that target here: its qemu.
set -euo pipefail
source .github/scripts/lib/target-runner.sh

TRIPLE="$1"
QEMU="$2"
SYSROOT="$3"

read -ra RUNNER <<< "$(target_runner "$QEMU" "$SYSROOT" "")"
bash tests/codegen/check-ffi-abi.sh build/spp "$TRIPLE" "$SYSROOT" "${RUNNER[@]}"

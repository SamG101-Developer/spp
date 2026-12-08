#!/usr/bin/env bash
# Send every instrumented process's profile to RUNNER_TEMP/prof,
# a merge pool: each binary's processes share 8 files rather
# than writing one each.
set -euo pipefail

mkdir -p "${RUNNER_TEMP}/prof"
echo "LLVM_PROFILE_FILE=${RUNNER_TEMP}/prof/%8m.profraw" >> "$GITHUB_ENV"

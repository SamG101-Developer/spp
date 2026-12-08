#!/usr/bin/env bash
# Run the codegen checks (tests/codegen/run.sh) against the
# lane's verified build/spp; arguments name checks to run alone.
set -euo pipefail
source .github/scripts/lib/binaries.sh

bash tests/codegen/run.sh "build/spp$(exe_suffix)" "$@"

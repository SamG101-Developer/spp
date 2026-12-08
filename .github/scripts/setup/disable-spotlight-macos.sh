#!/usr/bin/env bash
# Turn Spotlight indexing off for every volume. It indexes the
# files the tests write and took up to a quarter of a core on
# the 3-vCPU macOS runner (mdsync, mds, mds_stores). Not worth failing
# the job over, so a refusal only warns.
set -uo pipefail

if ! sudo mdutil -a -i off; then
  echo "::warning::could not turn Spotlight indexing off; tests may share the CPU with mds"
fi

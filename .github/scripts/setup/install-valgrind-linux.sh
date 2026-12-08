#!/usr/bin/env bash
# Build the pinned valgrind release into SPP_CI_VALGRIND_PREFIX,
# checksum first.
set -euo pipefail

source .github/scripts/lib/verified-fetch.sh
url="https://sourceware.org/pub/valgrind/valgrind-${VALGRIND_VERSION}.tar.bz2"
work="${RUNNER_TEMP}/valgrind"
verified_extract "$url" "$VALGRIND_SHA256" "$work" 1

(
  cd "$work"
  ./configure --prefix="$SPP_CI_VALGRIND_PREFIX" --quiet
  make --quiet -j "$(nproc)"
  make --quiet install
)
"${SPP_CI_VALGRIND_PREFIX}/bin/valgrind" --version

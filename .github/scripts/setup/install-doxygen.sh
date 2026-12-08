#!/usr/bin/env bash
# Install the pinned Doxygen release into SPP_CI_DOXYGEN_PREFIX,
# checksum first.
set -euo pipefail

source .github/scripts/lib/verified-fetch.sh
url="https://github.com/doxygen/doxygen/releases/download/Release_${DOXYGEN_VERSION//./_}/doxygen-${DOXYGEN_VERSION}.linux.bin.tar.gz"
verified_extract "$url" "$DOXYGEN_SHA256" "$SPP_CI_DOXYGEN_PREFIX" 1

#!/usr/bin/env bash
# Install the LLVM development libraries the project
# links against.
set -euo pipefail
source .github/scripts/lib/llvm-apt.sh

llvm_apt "$LLVM_LIB_VERSION" "llvm-${LLVM_LIB_VERSION}-dev"

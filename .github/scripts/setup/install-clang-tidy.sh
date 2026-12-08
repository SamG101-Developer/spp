#!/usr/bin/env bash
# Install clang-tidy at the pinned LLVM version, from
# apt.llvm.org.
set -euo pipefail
source .github/scripts/lib/llvm-apt.sh

llvm_apt "$LLVM_LIB_VERSION" "clang-tidy-${LLVM_LIB_VERSION}"
"clang-tidy-${LLVM_LIB_VERSION}" --version

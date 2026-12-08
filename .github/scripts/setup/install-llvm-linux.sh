#!/usr/bin/env bash
# Install the LLVM development libraries the project links
# against, and lld. CMAKE_LINKER_TYPE=LLD makes GCC pass
# -fuse-ld=lld, and GCC only ever looks for a plain 'ld.lld'
# on PATH.
set -euo pipefail
source .github/scripts/lib/llvm-apt.sh

llvm_apt "$LLVM_LIB_VERSION" "llvm-${LLVM_LIB_VERSION}-dev" "lld-${LLVM_LIB_VERSION}"
sudo ln -sf "/usr/lib/llvm-${LLVM_LIB_VERSION}/bin/ld.lld" /usr/bin/ld.lld
ld.lld --version

#!/usr/bin/env bash
# Run one kind of benchmark against build/spp and write its record
# to RUNNER_TEMP/record/<kind>.json: compile (benchmarks/run.py)
# or runtime (benchmarks/runtime.py, against Clang and rustc).
set -euo pipefail

kind="$1"
mkdir -p "${RUNNER_TEMP}/record"
record="${RUNNER_TEMP}/record/${kind}.json"
case "$kind" in
  compile) python3 benchmarks/run.py --spp build/spp --cachegrind --out "$record" ;;
  runtime)
    python3 benchmarks/runtime.py --spp build/spp --cc "clang-${LLVM_LIB_VERSION}" \
      --rustc "${SPP_CI_RUST_PREFIX}/bin/rustc" --cachegrind --out "$record"
    ;;
  *)
    echo "::error::unknown benchmark kind '${kind}'"
    exit 1
    ;;
esac

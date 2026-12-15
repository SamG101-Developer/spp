#!/usr/bin/env bash
# Run one libFuzzer target over the seed corpus and dictionary.
#
#   tests/fuzz/run.sh <build-dir> <target> <work-dir> [libFuzzer args...]
#
# <work-dir>/<target>/corpus keeps what the fuzzer finds between
# runs; crash, timeout and oom inputs land in .../crashes.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
readonly HERE
if (( $# < 3 )); then
    echo "usage: $0 <build-dir> <target> <work-dir> [libFuzzer args...]" >&2
    exit 2
fi
build="$(realpath "$1")" target="$2" work="$(realpath -m "$3")"
shift 3

binary="${build}/tests/fuzz/spp_fuzz_${target}"
if [[ ! -x "${binary}" ]]; then
    echo "no ${binary}: configure with -DSPP_FUZZ=ON and build spp_fuzz_${target}" >&2
    exit 2
fi

python3 "${HERE}/seeds.py" "${work}"
mkdir -p "${work}/${target}/corpus" "${work}/${target}/crashes"
cd "${work}/${target}"
exec "${binary}" \
    -dict="${work}/spp.dict" \
    -timeout=10 \
    -rss_limit_mb=4096 \
    -artifact_prefix=crashes/ \
    "$@" \
    corpus "${work}/seed"

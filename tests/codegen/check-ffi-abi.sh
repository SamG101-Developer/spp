#!/usr/bin/env bash

# Check that S++ and C agree on every call between them, by what each receives: "ffi_abi.py" writes structs and
# scalars of many shapes, passed and returned directly and through function values, and a C library that compares them
# with what was sent. A C program makes the same calls first, so a failure is not the library's.
#
# Runs natively by default. For another target, name it, with its gcc prefix and what runs its programs:
#
#   [JOBS=4] tests/codegen/check-ffi-abi.sh [path/to/spp] [triple gcc-prefix [runner ...]]
#   tests/codegen/check-ffi-abi.sh <spp> s390x-unknown-linux-gnu s390x-linux-gnu qemu-s390x -L /usr/s390x-linux-gnu

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TRIPLE="${2:-$(uname -m)-unknown-linux-gnu}"
PREFIX="${3:-}"
RUNNER=("${@:4}")
CC="${PREFIX:+${PREFIX}-}gcc"
# Some distributions package a cross gcc only by version ("...-gcc-14"), which spp links with too.
command -v "${CC}" > /dev/null || CC="$(compgen -c "${CC}-" | grep -E -- '-gcc-[0-9]+$' | sort -V | tail -1)"

# The hardening keys most cross targets have no backend support for, as in the cross-codegen lane.
CONFIG=""
if [[ -n "${PREFIX}" ]]; then
    CONFIG='
[binary.codegen]
sls = false
scrub = false
cfi = false
bti = false
pac_ret = false

[memory.stack]
split = false'
fi

gen="${WORK}/gen"
python3 "${HERE}/ffi_abi.py" emit "${gen}" || exit 1

"${CC}" -O1 -w -o "${gen}/control" "${gen}/control.c" || exit 1
if python3 "${HERE}/ffi_abi.py" run "${gen}/control" "${gen}/control.log" "${RUNNER[@]}" > "${gen}/control.out"; then
    ok "${TRIPLE}: C calling C"
else
    fail "${TRIPLE}: C calling C, so nothing below means anything" "${gen}/control.out"
fi

for mode in dev rel; do
    dir="${WORK}/${mode}/ffiabi"
    new_project "${dir}" "${CONFIG}"
    # The folder the target's libraries go in, as std's own are named: i386 for any 32-bit x86.
    lib="${dir}/ffi/abi/${PREFIX:-${HOST_FFI}}"
    lib="${lib/i686-linux-gnu/i386-linux-gnu}"
    mkdir -p "${lib}"
    "${CC}" -shared -fPIC -O2 -w -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=3 -Wl,-z,relro,-z,now,-z,separate-code \
        -o "${lib}/libabi.so" "${gen}/abi.c"
    cp "${gen}/stub.spp" "${dir}/ffi/abi/stub.spp"
    cp "${gen}/main.spp" "${dir}/src/main.spp"
    build_project "${TRIPLE} ${mode}" "${dir}" "${mode}" --target "${TRIPLE}" || { failures=$((failures + 1)); continue; }
    if python3 "${HERE}/ffi_abi.py" run "${EXE}" "${WORK}/${mode}.log" "${RUNNER[@]}" > "${WORK}/${mode}.out"; then
        ok "${mode}: $(cat "${WORK}/${mode}.out")"
    else
        fail "${mode}:" "${WORK}/${mode}.out"
    fi
done

finish

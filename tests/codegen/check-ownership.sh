#!/usr/bin/env bash
# platforms: linux macos windows

# Every way to build a value from others (a call, a literal, an object, an
# assignment, ...), from every kind of part, cut short in every way: parts run
# in the order written, and each value made is dropped exactly once.
# "ownership.py" writes the programs and says what each run must log, so no
# output is written by hand. To look at one case, "ownership.py emit <dir>
# <case number>" writes it alone.
#
#   [JOBS=4] [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-ownership.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
gen="${WORK}/gen"
python3 "${HERE}/ownership.py" emit "${gen}" || exit 1

# Build and run one program at one mode, leaving "<prog>.<mode>.status" (the
# exit code, or "build-failed") and "<prog>.<mode>.log" beside it.
run_one() {
    local prog="$1" mode="$2"
    local dir="${WORK}/${prog}-${mode}/ownership"
    new_project "${dir}"
    cp "${gen}/${prog}.spp" "${dir}/src/main.spp"
    if ! (cd "${dir}" && "${SPP}" build -m "${mode}" > "${dir}/build.log" 2>&1); then
        echo build-failed > "${gen}/${prog}.${mode}.status"
        cp "${dir}/build.log" "${gen}/${prog}.${mode}.log"
        return
    fi
    run_exe "$(find "${dir}/out" -type f \( -path "*/${mode}/ownership" -o -path "*/${mode}/ownership.exe" \) \
        | head -1)" "${gen}/${prog}.${mode}.log"
    echo "${RC}" > "${gen}/${prog}.${mode}.status"
}

# Cloned once, before the builds that share it start side by side.
std_vcs > /dev/null

jobs=0
for source in "${gen}"/*.spp; do
    prog="$(basename "${source}" .spp)"
    for mode in dev rel; do
        run_one "${prog}" "${mode}" &
        jobs=$((jobs + 1))
        if (( jobs >= ${JOBS:-4} )); then
            wait
            jobs=0
        fi
    done
done
wait

python3 "${HERE}/ownership.py" judge "${gen}" || failures=$((failures + 1))
finish

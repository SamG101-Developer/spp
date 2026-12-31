#!/usr/bin/env bash
# platforms: linux macos windows

# Every way to write a compile-time value in a type (a literal, a call, a
# constant, ...), in every place a type is written, used in every way: each does
# what the literal does there. "value_types.py" writes the programs, so no
# output is written by hand. To look at one case, "value_types.py emit <dir>
# <case number>" writes it alone. Built at dev only: what differs between the
# spellings is settled before any code is generated.
#
#   [JOBS=4] tests/codegen/check-value-types.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
gen="${WORK}/gen"
python3 "${HERE}/value_types.py" emit "${gen}" || exit 1

# Build and run one program, leaving "<prog>.status" (the exit code, or
# "build-failed" and the compiler's) and "<prog>.log" beside it.
run_one() {
    local prog="$1" rc=0
    local dir="${WORK}/${prog}/valuetypes"
    new_project "${dir}"
    cp -r "${gen}/${prog}/src" "${dir}/"
    # The outer redirect is for bash's own line on a crash, which a known failure can be.
    { (cd "${dir}" && "${SPP}" build -m dev > "${gen}/${prog}.log" 2>&1) || rc=$?; } 2> /dev/null
    if (( rc != 0 )); then
        echo "build-failed: ${rc}" > "${gen}/${prog}.status"
    else
        run_exe "$(find "${dir}/out" -type f \( -path "*/dev/valuetypes" -o -path "*/dev/valuetypes.exe" \) \
            | head -1)" "${gen}/${prog}.log"
        echo "${RC}" > "${gen}/${prog}.status"
    fi
    rm -rf "${WORK:?}/${prog}"
}

run_all() {
    local prog jobs=0
    for prog in "$@"; do
        run_one "${prog}" &
        jobs=$((jobs + 1))
        if (( jobs >= ${JOBS:-4} )); then
            wait
            jobs=0
        fi
    done
    wait
}

# Cloned once, before the builds that share it start side by side.
std_vcs > /dev/null

programs=()
for dir in "${gen}"/*/; do programs+=("$(basename "${dir}")"); done
run_all "${programs[@]}"

# If nothing builds, the cause is no case's: running all 1500 alone would only
# repeat it, for over an hour.
unbuilt="$(grep -l '^build-failed' "${gen}"/*.status | wc -l)"
if (( unbuilt == ${#programs[@]} )); then
    fail "no program built; the first one's build" "${gen}/${programs[0]}.log"
    finish
fi

# A program that failed says nothing of its other cases, so each is run alone.
again="$(python3 "${HERE}/value_types.py" split "${gen}")"
# shellcheck disable=SC2086 # one word per program
[[ -n "${again}" ]] && run_all ${again}

python3 "${HERE}/value_types.py" judge "${gen}" || failures=$((failures + 1))
finish

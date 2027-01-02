#!/usr/bin/env bash
# platforms: linux macos windows

# A class laid out by each convention ("spp", "C", "!ffi", transparent, a
# tuple), of many fields and kinds, in every use its layout matters to: each
# field reads as written, nothing beside it is overwritten, it measures as its
# convention says, and what it owns is dropped once. "abi_layouts.py" writes the
# programs and says what each must log, so no output is written by hand. To look
# at one case, "abi_layouts.py emit <dir> <case number>" writes it alone. What C
# receives is "check-ffi-abi.sh".
#
#   [JOBS=4] [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-abi-layouts.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
gen="${WORK}/gen"
python3 "${HERE}/abi_layouts.py" emit "${gen}" || exit 1

# Build and run one program at one mode, leaving "<prog>.<mode>.status" (the
# exit code, or "build-failed" and the compiler's) and "<prog>.<mode>.log".
run_one() {
    local prog="$1" mode="$2" rc=0
    local dir="${WORK}/${prog}-${mode}/abilayouts"
    new_project "${dir}"
    cp "${gen}/${prog}.spp" "${dir}/src/main.spp"
    # The outer redirect is for bash's own line on a crash.
    { (cd "${dir}" && "${SPP}" build -m "${mode}" > "${gen}/${prog}.${mode}.log" 2>&1) || rc=$?; } 2> /dev/null
    if (( rc != 0 )); then
        echo "build-failed: ${rc}" > "${gen}/${prog}.${mode}.status"
    else
        run_exe "$(find "${dir}/out" -type f \( -path "*/${mode}/abilayouts" -o -path "*/${mode}/abilayouts.exe" \) \
            | head -1)" "${gen}/${prog}.${mode}.log" 2> /dev/null
        echo "${RC}" > "${gen}/${prog}.${mode}.status"
    fi
    rm -rf "${WORK:?}/${prog}-${mode}"
}

run_all() {
    local prog mode modes jobs=0
    for prog in "$@"; do
        modes="dev rel"
        # A known failure is only there to say when it is fixed.
        [[ "${prog}" == known* ]] && modes=dev
        for mode in ${modes}; do
            run_one "${prog}" "${mode}" &
            jobs=$((jobs + 1))
            if (( jobs >= ${JOBS:-4} )); then
                wait
                jobs=0
            fi
        done
    done
    wait
}

# Cloned once, before the builds that share it start side by side.
std_vcs > /dev/null

programs=()
for source in "${gen}"/*.spp; do programs+=("$(basename "${source}" .spp)"); done
run_all "${programs[@]}"

# If nothing builds, the cause is no case's, and running each alone would only
# repeat it.
if ! grep -qv '^build-failed' "${gen}"/*.status; then
    fail "no program built; the first one's build" "${gen}/${programs[0]}.dev.log"
    finish
fi

# A program that failed says nothing of its other cases, so each is run alone.
again="$(python3 "${HERE}/abi_layouts.py" split "${gen}")"
# shellcheck disable=SC2086 # one word per program
[[ -n "${again}" ]] && run_all ${again}

python3 "${HERE}/abi_layouts.py" judge "${gen}" || failures=$((failures + 1))
finish

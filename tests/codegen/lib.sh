# shellcheck shell=bash
# What every codegen check shares: a scratch project with std in it, an ffi
# library built into it, a build, a run, and the tally. Sourced with the
# check's own arguments:
#
#   source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"
#
# The first argument is the spp binary (the release build by default), and
# SPPC_LIB, if set, replaces the vendored libsppc.so in every project, to check
# a runtime that has not been shipped into SPP-STL yet. STD_BRANCH (master by
# default) is the SPP-STL branch every project builds against, for a compiler
# change that needs a std change not merged yet. STD_DIR, if set, is a local
# SPP-STL checkout (../spp-stl) whose tracked changes, committed or not, are
# applied over master's: a compiler and std change made together, before
# either is pushed. New untracked files in it are not carried.

set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
readonly ROOT
SPP="$(realpath "${1:-${ROOT}/cmake-build-release-wsl-dev/spp}")"
readonly SPP
readonly FIXTURE="${ROOT}/tests/test_outputs"
readonly SPPC_LIB="${SPPC_LIB:-}"
HOST_FFI="$(uname -m)-linux-gnu"
readonly HOST_FFI
readonly STD_GIT="https://github.com/SamG101-Developer/SPP-STL"
readonly STD_BRANCH="${STD_BRANCH:-master}"
readonly STD_DIR="${STD_DIR:-}"

WORK="$(mktemp -d)"
readonly WORK
trap 'rm -rf "${WORK}"' EXIT

failures=0

# Where projects copy std from: the gtest fixture's checkout when there is one
# (it is on master), or else one clone per script run, rather than one per
# build. Each build still pulls it, so either is current.
std_vcs() {
    if [[ -z "${STD_DIR}" && "${STD_BRANCH}" == master && -d "${FIXTURE}/vcs/std" ]]; then
        echo "${FIXTURE}/vcs"
        return
    fi
    if [[ ! -d "${WORK}/vcs/std" ]]; then
        if [[ -n "${STD_DIR}" && "${STD_BRANCH}" == master && -d "${FIXTURE}/vcs/std" ]]; then
            # The gtest fixture's copy may be behind master, which a build
            # would fast-forward to, refused over the uncommitted diff.
            mkdir -p "${WORK}/vcs" && cp -r "${FIXTURE}/vcs/std" "${WORK}/vcs/std"
            git -C "${WORK}/vcs/std" pull -q --ff-only origin "${STD_BRANCH}" >&2
        else
            git clone -q --branch "${STD_BRANCH}" "${STD_GIT}" "${WORK}/vcs/std" >&2
        fi
        # Master stays checked out, so each build's pull of it is a no-op; the
        # local tree's difference from it rides on top, uncommitted.
        # A failed apply removes the checkout, so every later project fails
        # too rather than building against plain master ("exit" only leaves
        # the "$(std_vcs)" subshell).
        if [[ -n "${STD_DIR}" ]]; then
            git -C "${STD_DIR}" diff --binary "$(git -C "${WORK}/vcs/std" rev-parse HEAD)" \
                | git -C "${WORK}/vcs/std" apply --allow-empty - >&2 || {
                echo "STD_DIR: the diff did not apply" >&2
                rm -rf "${WORK}/vcs/std"
                exit 1
            }
        fi
    fi
    echo "${WORK}/vcs"
}

# A project in "dir", named after it (the executable takes the project
# directory's name), with std and an "spp.toml" holding "config" after the
# [project] and [vcs] sections.
new_project() {
    local dir="$1" config="${2:-}"
    mkdir -p "${dir}/src"
    cp -r "$(std_vcs)" "${dir}/vcs"
    # Pulled first, so the build's own pull has nothing to merge over the
    # replaced library.
    if [[ -n "${SPPC_LIB}" ]]; then
        git -C "${dir}/vcs/std" pull -q origin "${STD_BRANCH}"
        find "${dir}" -name libsppc.so -exec cp "${SPPC_LIB}" {} \;
    fi

    # AArch64 Mach-O has no sls (LLVM's thunks do not link there), and a build
    # with it on, as it is by default, is refused.
    if [[ "$(uname -s)-$(uname -m)" == Darwin-arm64 && "${config}" != *"sls ="* ]]; then
        local section="[binary.codegen]"
        [[ "${config}" == *"${section}"* ]] || config+=$'\n'"${section}"
        # Not "${config/.../...}": macOS's own bash (3.2) keeps the quotes in it.
        config="${config%%"${section}"*}${section}"$'\nsls = false'"${config#*"${section}"}"
    fi

    cat > "${dir}/spp.toml" <<EOF
[project]
name = "$(basename "${dir}")"
version = "0.1.0"
build = "exe"

[vcs]
std = { git = "${STD_GIT}", branch = "${STD_BRANCH}" }
${config}
EOF
}

# The ffi package "pkg": a host library built from "source" (C, or C++ for a
# ".cpp"), hardened the way the runtime is, and the stub read from stdin.
# "-z separate-code" is GNU ld's default on x86-64 but not on AArch64, and
# spp refuses a library whose code shares a page with its ELF header
# (segments_ffi), so it is asked for outright.
add_ffi() {
    local dir="$1" pkg="$2" source="$3"
    local cc=cc
    [[ "${source}" == *.cpp ]] && cc=c++
    mkdir -p "${dir}/ffi/${pkg}/${HOST_FFI}"
    "${cc}" -shared -fPIC -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=3 -Wl,-z,relro,-z,now,-z,separate-code \
        -o "${dir}/ffi/${pkg}/${HOST_FFI}/lib${pkg}.so" "${source}"
    cat > "${dir}/ffi/${pkg}/stub.spp"
}

# Build "dir" at "mode", with any further arguments passed to "spp build",
# leaving the executable in EXE and the program's own object in OBJ, and the IR
# ("--emit-ir") for the checks that read it. On a failure, reports it against
# "name" and returns 1; the caller counts it.
build_project() {
    local name="$1" dir="$2" mode="$3"
    shift 3
    EXE="" OBJ=""
    if ! (cd "${dir}" && "${SPP}" build -m "${mode}" --emit-ir "$@" > "${dir}/build.log" 2>&1); then
        echo "FAIL  ${name}: build failed, see below"
        tr '\r' '\n' < "${dir}/build.log" | grep -v '^\s*$' | tail -20
        return 1
    fi
    # The executable is "<name>.exe" on Windows.
    EXE="$(find "${dir}/out" -type f \( -path "*/${mode}/$(basename "${dir}")" \
        -o -path "*/${mode}/$(basename "${dir}").exe" \) | head -1)"
    OBJ="$(find "${dir}/out" -type f -path "*/${mode}/llvm/spp.o" | head -1)"
    if [[ -z "${EXE}" || -z "${OBJ}" ]]; then
        echo "FAIL  ${name}: no executable or object under ${dir}/out"
        return 1
    fi
}

# The ffi library "pkg" in "dir" cut to its first 100 bytes, which LLVM cannot
# read as an object, then a rel build that must fail saying so: a hardening
# check that cannot read a library refuses it rather than passing it.
check_unreadable_ffi() {
    local name="$1" dir="$2" pkg="$3"
    local lib="${dir}/ffi/${pkg}/${HOST_FFI}/lib${pkg}.so"
    head -c 100 "${lib}" > "${lib}.cut" && mv "${lib}.cut" "${lib}"
    if (cd "${dir}" && "${SPP}" build -m rel > "${dir}/build.log" 2>&1); then
        fail "${name}: the build succeeded" "${dir}/build.log"
    elif tr '\r' '\n' < "${dir}/build.log" | grep -qF "cannot read 'ffi/${pkg}/${HOST_FFI}/lib${pkg}.so'"; then
        ok "${name}: the build failed, saying it cannot read the library"
    else
        fail "${name}: the build failed without saying it cannot read the library" "${dir}/build.log"
    fi
}

# Run "exe" with its output in "log" and its exit code in RC. Never through a
# pipe, which would report the pipe's status and hide a crash. A run still
# going after RUN_TIMEOUT seconds (60) is killed and failed here: no check
# expects a hang, and one that hangs the same way twice compares equal.
#
# macOS has no "timeout" unless coreutils is installed, as "gtimeout"; with
# neither, the run has no limit.
run_exe() {
    local limit=()
    if command -v timeout > /dev/null; then
        limit=(timeout --kill-after=5 "${RUN_TIMEOUT:-60}")
    elif command -v gtimeout > /dev/null; then
        limit=(gtimeout --kill-after=5 "${RUN_TIMEOUT:-60}")
    fi
    ${limit[@]+"${limit[@]}"} "$1" > "$2" 2>&1
    # shellcheck disable=SC2034 # read by the checks
    RC=$?
    if (( RC == 124 || RC == 137 )); then
        echo "timed out after ${RUN_TIMEOUT:-60}s" >> "$2"
        fail "$(basename "$1"): still running after ${RUN_TIMEOUT:-60}s" "$2"
    fi
}

ok() {
    echo "ok    $1"
}

# Report a failed case, with the head of "log" (if given) under it.
fail() {
    local message="$1" log="${2:-}"
    echo "FAIL  ${message}"
    [[ -n "${log}" ]] && sed 's/^/        /' "${log}" | head -12
    failures=$((failures + 1))
}

# Whether "tool" (a name on PATH, or a path) can be run, for the part of a
# check "what" names. Without it that part is skipped, except where CI sets
# SPP_CI_REQUIRE_TOOLS: there the image is meant to have it, and a check that
# skipped would pass having checked nothing, so the case fails instead.
have_tool() {
    local tool="$1" what="$2"
    command -v "${tool}" > /dev/null && return 0
    if [[ -n "${SPP_CI_REQUIRE_TOOLS:-}" ]]; then
        fail "${what}: ${tool} is not installed, and SPP_CI_REQUIRE_TOOLS is set"
    else
        echo "skip  ${what}: no ${tool}"
    fi
    return 1
}

# For a check that needs "tool" throughout: skipped whole without it, or
# failed under SPP_CI_REQUIRE_TOOLS (see "have_tool").
need_tool() {
    local tool="$1"
    command -v "${tool}" > /dev/null && return 0
    if [[ -n "${SPP_CI_REQUIRE_TOOLS:-}" ]]; then
        echo "FAIL  ${tool} is not installed, and SPP_CI_REQUIRE_TOOLS is set"
        exit 1
    fi
    echo "skipped: no ${tool}"
    exit 0
}

# For a check that reads one architecture's disassembly.
require_x86_64() {
    if [[ "$(uname -m)" != "x86_64" ]]; then
        echo "skipped: the disassembly checked is x86's"
        exit 0
    fi
}

# For a check built for aarch64-unknown-linux-gnu and run under qemu: the cross
# gcc (its ffi helper), objdump and qemu, and the sysroot qemu loads from.
readonly AARCH64_SYSROOT=/usr/aarch64-linux-gnu
require_aarch64_cross() {
    local tool
    for tool in aarch64-linux-gnu-gcc aarch64-linux-gnu-objdump qemu-aarch64; do
        if ! command -v "${tool}" > /dev/null; then
            echo "skipped: no ${tool}"
            exit 0
        fi
    done
    if [[ ! -d "${AARCH64_SYSROOT}" ]]; then
        echo "skipped: no AArch64 sysroot at ${AARCH64_SYSROOT}"
        exit 0
    fi
}

finish() {
    if (( failures > 0 )); then
        echo "${failures} case(s) failed"
        exit 1
    fi
    echo "all cases passed"
}

#!/usr/bin/env bash

# Check that "!ffi" functions are declared as the target's C calling convention takes their parameters, not as their
# LLVM values, each as clang lowers that prototype for the target:
#  - a struct by value: "sppc_pthread_create" takes "sppc_closure" (two pointers), which 32-bit PowerPC takes "byval",
#    s390x and Windows x64 as a pointer to a copy, x86_64 Linux as two pointers and Windows arm64 as two integers (every
#    other shape and target is in "check-ffi-abi.sh", by what C receives);
#  - a small integer: s390x extends an "int" by its signedness ("sppc_open"'s flags and mode), riscv64 sign-extends
#    either, and x86_64 neither; the "int" returned is extended where its argument is.
# Without either, sppc read garbage on ppc32 and s390x: every thread crashed, and clocks and sockets failed by chance.
# On Windows x64 the closure's environment was read as "out", so a capture-less thread wrote its handle to address 0.
# A "byval" struct is marked on the call too, and its copy still filled once optimised: with "byval" on the declaration
# only, LLVM deleted the copy's stores, and "sppc_pthread_once" ran an uninitialised closure on ppc32.
# Only emitted, not linked or run, so no cross toolchain is needed; skipped by an spp without those backends (the
# default build: "-DSPP_ALL_TARGETS=ON" links them), so it is run in the cross-codegen lane.
#
#   tests/codegen/check-c-abi.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' PROGRAM <<'SPP'
fun main() -> Void {
    let h = std::threading::thread::spawn(|| -> Void { }).expect("spawn failed")
    h.join().expect("join failed")
    let once = std::threading::once::Once::new()
    once.call_once(|| { std::console::println("once") })
    let now = std::time::time_point::TimePoint::now()
    let path = std::fs::path::Path::new("/nonexistent")
    let file = std::fs::file::File::open(&path, std::fs::file::FileMode().read())
    drop(file)
    drop(path)
}
SPP

# The hardening keys these targets have no backend support for, as in the cross-codegen lane.
read -r -d '' CONFIG <<'TOML'
[binary.codegen]
sls = false
scrub = false
cfi = false
bti = false
pac_ret = false

[memory.stack]
split = false
TOML

# Build for "triple", then expect each remaining argument in the declaration of the "sppc_*" function it names. A named
# struct type in the declaration is compared as its body.
check() {
    local triple="$1"
    shift
    # One folder per triple: two x86_64 triples sharing one would leave the first's "lto.ll" for the second to find.
    local dir="${WORK}/c-abi-${triple}/cabi"
    new_project "${dir}" "${CONFIG}"
    printf '%s\n' "${PROGRAM}" > "${dir}/src/main.spp"
    # The link may fail without the target's gcc; only the IR is read.
    (cd "${dir}" && "${SPP}" build -m rel --target "${triple}" --emit-ir > "${dir}/build.log" 2>&1)
    if grep -q 'No llvm backend for target' "${dir}/build.log"; then
        echo "skipped: this spp has no ${triple%%-*} backend (build it with -DSPP_ALL_TARGETS=ON)"
        exit 0
    fi
    local ir
    ir="$(find "${dir}/out" -type f -path '*/rel/llvm/lto.ll' | head -1)"
    if [[ -z "${ir}" ]]; then
        fail "${triple}: no IR emitted" "${dir}/build.log"
        return
    fi
    local want fn got name body
    for want in "$@"; do
        fn="$(grep -oE '@sppc_[a-z_]+' <<< "${want}")"
        got="$(grep -m1 -oE "declare[^@]*${fn}\\([^#]*" "${ir}")"
        while read -r name; do
            [[ -n "${name}" ]] || continue
            body="$(grep -m1 -F "${name} = type " "${ir}")"
            got="${got//"${name}"/"${body#*= type }"}"
        done < <(grep -oE '%("[^"]*"|[-a-zA-Z$._0-9]+)' <<< "${got}" | sort -ru)
        if [[ "${got}" == *"${want}"* ]]; then
            ok "${triple}: ${want}..."
        else
            fail "${triple}: want ${want}..., got: ${got:-no declaration}"
        fi
    done
}

# In the IR "check" left for "triple": every call of "fn" passes a "byval" copy, which something stores to.
check_byval_call() {
    local triple="$1" fn="$2" ir call slot calls=0
    ir="$(find "${WORK}/c-abi-${triple}/cabi/out" -type f -path '*/rel/llvm/lto.ll' | head -1)"
    [[ -n "${ir}" ]] || return  # Reported by "check".
    while read -r call; do
        calls=$((calls + 1))
        slot="$(sed -nE 's/.* byval\(.*\) align [0-9]+ (%[-a-zA-Z$._0-9]+).*/\1/p' <<< "${call}")"
        if [[ -z "${slot}" ]]; then
            fail "${triple}: a call of ${fn} is not marked byval: ${call}"
        elif ! grep -qE "store .*, ptr ${slot//./\\.}," "${ir}"; then
            fail "${triple}: the byval copy ${slot} passed to ${fn} is never filled"
        else
            ok "${triple}: ${fn} is passed a filled byval copy"
        fi
    done < <(grep -E "call .*@${fn}\(" "${ir}")
    [[ "${calls}" -gt 0 ]] || fail "${triple}: no call of ${fn}"
}

check powerpc-unknown-linux-gnu \
    '@sppc_pthread_create(ptr noundef byval({ ptr, ptr }) align 4, '
check_byval_call powerpc-unknown-linux-gnu sppc_pthread_once
check s390x-unknown-linux-gnu \
    '@sppc_pthread_create(ptr noundef, ' \
    '@sppc_open(ptr noundef, i32 noundef signext, i32 noundef zeroext, ' \
    'signext i32 @sppc_clock_gettime(i32 noundef signext, '
check riscv64-unknown-linux-gnu \
    '@sppc_open(ptr noundef, i32 noundef signext, i32 noundef signext, ' \
    'signext i32 @sppc_clock_gettime(i32 noundef signext, '
check x86_64-unknown-linux-gnu \
    '@sppc_pthread_create({ ptr, ptr }, ' \
    'noundef i32 @sppc_open(ptr noundef, i32 noundef, i32 noundef, ' \
    'noundef i32 @sppc_clock_gettime(i32 noundef, '
check x86_64-pc-windows-msvc \
    '@sppc_pthread_create(ptr noundef, '
check aarch64-pc-windows-msvc \
    '@sppc_pthread_create([2 x i64], '

finish

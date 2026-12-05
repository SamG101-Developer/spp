#!/usr/bin/env bash

# End-to-end check that an array of 65536 or more elements builds and runs, in dev and rel: a constant one (zeros and
# not), a repeated non-constant element, a copy, one passed by value, one returned, one held in a field, one chosen by
# a "case" (a "phi"), and explicit literals: 70000 constants written out (a pasted CSV, whose constant was built
# quadratically, 2 GB at 8000) and a non-constant one. LLVM's instruction selection splits a whole-array load, store or
# argument into a node per element and crashes at 65536 ("llvm-large-aggregate-values-crash"), so a large array is kept
# in memory: copied with memcpy/memset, passed byval and returned through an out-pointer. The dev IR is checked for it,
# and for a small array still passed by value (no cost to small arrays). A large array coerced element by element
# ("[Some[S32]; 200_uz]" into "[Opt[S32]; 200_uz]"), alone or in a tuple, is coerced through memory in a loop: built as
# a value it was a stored "insertvalue" the lowering cannot handle (an ICE).
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-large-arrays.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

# Bounded: without the lowering, each build of the program below took ~1.8 GB and wrote 24 MB of IR, so a regression
# must fail here, not exhaust the runner.
ulimit -v 6000000

read -r -d '' PROGRAM <<'SPP'
use std::console::println
cls Big {
    !public data: [U8; 70000_uz]
}
fun take(a: [U8; 70000_uz]) -> U8 {
    ret a[69999_uz]@
}
fun make(x: U8) -> [U8; 70000_uz] {
    ret [x; 70000_uz]
}
fun small(a: [U8; 4_uz]) -> U8 {
    ret a[3_uz]@
}
fun pick(b: Bool) -> [U8; 70000_uz] {
    ret case b of {
        == true { [1_u8; 70000_uz] }
        else { [2_u8; 70000_uz] }
    }
}
fun main() -> Void {
    let z = [0_u8; 70000_uz]
    let s = [7_u8; 70000_uz]
    let mut x = 3_u8
    let r = [x; 70000_uz]
    let c = r
    let m = make(x)
    let h = Big(data=s)
    println("{} {} {} {} {} {}", z[69999_uz]@, s[12345_uz]@, take(c), m[0_uz]@, h.data[69999_uz]@, small([1_u8, 2_u8, 3_u8, 4_u8]))
    let b = x == 3_u8
    let k = case b of {
        == true { [4_u8; 70000_uz] }
        else { [5_u8; 70000_uz] }
    }
    let csv = [CSV_ELEMENTS]
    let mixed = [x, MIXED_ELEMENTS]
    println("{} {} {} {} {}", pick(false)[69999_uz]@, k[0_uz]@, csv[250_uz]@, csv[69999_uz]@, mixed[0_uz]@)
}
SPP

# The explicit literals, written out: 70000 constants (each "i % 251") and 2000 elements led by a non-constant one.
CSV="$(seq 0 69999 | awk '{ printf "%s%d_u8", (NR > 1 ? ", " : ""), $1 % 251 }')"
MIXED="$(seq 1 1999 | awk '{ printf "%s%d_u8", (NR > 1 ? ", " : ""), $1 % 7 }')"
PROGRAM="${PROGRAM//CSV_ELEMENTS/${CSV}}"
PROGRAM="${PROGRAM//MIXED_ELEMENTS/${MIXED}}"

WANT="0 7 3 3 7 4
2 4 250 221 3"

for mode in dev rel; do
    dir="${WORK}/large-arrays-${mode}"
    new_project "${dir}"
    printf '%s\n' "${PROGRAM}" > "${dir}/src/main.spp"
    if ! build_project "large-arrays [${mode}]" "${dir}" "${mode}"; then
        failures=$((failures + 1))
        continue
    fi
    run_exe "${EXE}" "${dir}/run.log"
    if (( RC != 0 )) || [[ "$(cat "${dir}/run.log")" != "${WANT}" ]]; then
        fail "large-arrays [${mode}]: wrong result (exit ${RC})" "${dir}/run.log"
        continue
    fi
    ok "large-arrays [${mode}]"

    # The module as codegen left it: no whole large array loaded or stored, the large parameter passed by pointer, the
    # small one still by value, and the repeated element a loop (not a store per element, ~12 MB of IR).
    [[ "${mode}" == "dev" ]] || continue
    ll="$(find "${dir}/out" -path '*/dev/llvm/main.ll' | head -1)"
    if [[ -z "${ll}" ]]; then
        fail "large-arrays [ir]: no main.ll"
        continue
    fi
    if grep -qE '(load|store|phi) \[70000 x i8\]' "${ll}"; then
        fail "large-arrays [ir]: a whole [70000 x i8] is still loaded, stored or joined" "${ll}"
    elif ! grep -qE '^define .*@"main::take[^(]*\(ptr [^,)]*byval\(\[70000 x i8\]\)' "${ll}"; then
        fail "large-arrays [ir]: the large parameter is not passed byval" "${ll}"
    elif ! grep -qE '^define .*@"main::small[^(]*\(\[4 x i8\]' "${ll}"; then
        fail "large-arrays [ir]: the small array is no longer passed by value" "${ll}"
    elif (( $(stat -c %s "${ll}") > 4000000 )); then
        fail "large-arrays [ir]: main.ll is $(stat -c %s "${ll}") bytes (the repeated element unrolled?)"
    else
        ok "large-arrays [ir]"
    fi
done

# Large arrays, alone and in a tuple, coerced element by element into a variant element type.
read -r -d '' COERCE <<'SPP'
use std::console::println
fun last(b: [Opt[S32]; 200_uz]) -> S32 {
    ret case b[199_uz]@ of {
        is Some(val) { val }
        else { -1 }
    }
}
fun main() -> Void {
    let mut x = 3_s32
    let a = [Some(val=x); 200_uz]
    let b: [Opt[S32]; 200_uz] = a
    let t = ([Some(val=x); 200_uz], 1_u8)
    let u: ([Opt[S32]; 200_uz], U8) = t
    println("{} {}", last(b), last(u.0))
}
SPP

for mode in dev rel; do
    dir="${WORK}/large-arrays-coerce-${mode}"
    new_project "${dir}"
    printf '%s\n' "${COERCE}" > "${dir}/src/main.spp"
    if ! build_project "large-arrays coerce [${mode}]" "${dir}" "${mode}"; then
        failures=$((failures + 1))
        continue
    fi
    run_exe "${EXE}" "${dir}/run.log"
    if (( RC != 0 )) || [[ "$(cat "${dir}/run.log")" != "3 3" ]]; then
        fail "large-arrays coerce [${mode}]: wrong result (exit ${RC})" "${dir}/run.log"
    else
        ok "large-arrays coerce [${mode}]"
    fi
done

finish

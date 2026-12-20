#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check that a write through a place reaches the object itself, in dev and rel: a field written or
# compound-assigned through a deref ("p@.a = x", "arr[mut i]@.b += x", "v[mut i]@.a = x"), a field borrowed through one
# ("&mut p@.b"), and a mutating method on a field through one ("bs[mut i]@.items.append(x)"). The field's base was
# built in a temporary copy of the dereferenced value, so each write was lost, and a "Vec" field grown through it
# freed the real buffer. The unit tests only build these.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-place-writes.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' PROGRAM <<'SPP'
use std::console::println
cls P {
    !public a: U8
    !public b: U64
}
cls N {
    !public a: U8
    !public s: Str
}
cls Bucket {
    !public items: Vec[U64]
}
fun set(p: &mut P) -> Void {
    p@.a = 77_u8
    p@.b += 5_u64
}
fun inc(x: &mut U64) -> Void {
    x@ += 1_u64
}
fun main() -> Void {
    let mut q = P(a=1_u8, b=2_u64)
    set(&mut q)
    println("{} {}", q.a, q.b)
    inc(&mut q.b)
    println("{}", q.b)
    let mut arr = [P(a=1_u8, b=2_u64), P(a=3_u8, b=4_u64)]
    arr[mut 1_uz]@.b += 100_u64
    arr[mut 0_uz]@.a = 50_u8
    inc(&mut arr[mut 0_uz]@.b)
    println("{} {} {}", arr[0_uz]@.a, arr[0_uz]@.b, arr[1_uz]@.b)
    let mut v = Vec[N]()
    v.append(N(a=5_u8, s=Str::from("a string long enough to live on the heap")))
    v[mut 0_uz]@.a = 60_u8
    println("{}", v[0_uz]@.a)
    let mut bs = Vec[Bucket]()
    bs.append(Bucket(items=Vec[U64]()))
    let mut i = 0_u64
    loop i < 1000_u64 {
        bs[mut 0_uz]@.items.append(i)
        i += 1_u64
    }
    println("{} {}", bs[0_uz]@.items.len(), bs[0_uz]@.items[999_uz]@)
}
SPP

read -r -d '' WANT <<'OUT'
77 7
8
50 3 104
60
1000 999
OUT

for mode in dev rel; do
    dir="${WORK}/place-writes-${mode}"
    new_project "${dir}"
    printf '%s\n' "${PROGRAM}" > "${dir}/src/main.spp"
    if ! build_project "place-writes [${mode}]" "${dir}" "${mode}"; then
        failures=$((failures + 1))
        continue
    fi
    run_exe "${EXE}" "${dir}/run.log"
    diff -u --label want --label got <(printf '%s\n' "${WANT}") "${dir}/run.log" > "${dir}/run.diff"
    if (( RC != 0 )) || [[ -s "${dir}/run.diff" ]]; then
        fail "place-writes [${mode}]: a write through a place was lost (exit ${RC})" "${dir}/run.diff"
    else
        ok "place-writes [${mode}]"
    fi
done

finish

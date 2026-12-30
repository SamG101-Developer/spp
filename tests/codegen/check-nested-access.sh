#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check that a chained member access reaches the right element, in
# dev and rel. "t.1.2.3" is three accesses, not one by the decimal "1.2", and
# each level is offset into the one before it. Every element has its own value,
# and the widths are mixed so that a wrong offset reads something else:
#   - tuples three deep, fields three deep, and the two (and an array) mixed;
#   - off a local, a borrow, and a call's result (indexed in a temporary);
#   - written to: the element changes and its neighbours do not.
# The unit tests only analyse these.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-nested-access.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' PROGRAM <<'SPP'
use std::console::println
cls Inner {
    !public tag: U8
    !public val: U64
    !public pair: (U8, S32)
}
cls Middle {
    !public pad: U8
    !public inner: Inner
    !public num: U32
}
cls Outer {
    !public key: U16
    !public middle: Middle
}
fun make_tuple() -> (U8, (U16, U32, (U8, U64, U16, S32))) {
    ret (1_u8, (2_u16, 3_u32, (4_u8, 5_u64, 6_u16, 7_s32)))
}
fun make_inner() -> Inner {
    ret Inner(tag=11_u8, val=12_u64, pair=(13_u8, 14_s32))
}
fun make_outer() -> Outer {
    ret Outer(key=15_u16, middle=Middle(pad=16_u8, inner=make_inner(), num=17_u32))
}
fun borrowed_tuple(t: &Tup[U8, (U16, U32, (U8, U64, U16, S32))]) -> S32 {
    ret t.1.2.3
}
fun borrowed_field(o: &Outer) -> U64 {
    ret o.middle.inner.val
}
fun main() -> Void {
    let mut t = make_tuple()
    println("tuple {} {} {}", t.0, t.1.0, t.1.1)
    println("tuple deep {} {} {} {}", t.1.2.0, t.1.2.1, t.1.2.2, t.1.2.3)
    println("tuple borrow {}", borrowed_tuple(&t))
    println("tuple call {} {}", make_tuple().1.1, make_tuple().1.2.3)

    let mut o = make_outer()
    println("field {} {} {}", o.key, o.middle.pad, o.middle.num)
    println("field deep {} {}", o.middle.inner.tag, o.middle.inner.val)
    println("field borrow {}", borrowed_field(&o))
    println("field call {}", make_outer().middle.inner.val)

    println("tuple in field {} {}", o.middle.inner.pair.0, o.middle.inner.pair.1)
    let m = (21_u8, (22_u16, make_inner()))
    println("field in tuple {} {} {}", m.1.0, m.1.1.val, m.1.1.pair.1)
    let a = [(31_u8, [32_u32, 33_u32, 34_u32]), (35_u8, [36_u32, 37_u32, 38_u32])]
    println("array {} {} {}", a.0.1.2, a.1.0, a.1.1.2)

    t.1.2.1 = 50_u64
    println("tuple write {} {} {} {}", t.1.2.0, t.1.2.1, t.1.2.2, t.1.2.3)
    o.middle.inner.val = 120_u64
    o.middle.inner.pair.1 = 140_s32
    println("field write {} {} {} {} {}", o.middle.inner.tag, o.middle.inner.val, o.middle.inner.pair.0, o.middle.inner.pair.1, o.middle.num)
}
SPP

read -r -d '' WANT <<'OUT'
tuple 1 2 3
tuple deep 4 5 6 7
tuple borrow 7
tuple call 3 7
field 15 16 17
field deep 11 12
field borrow 12
field call 12
tuple in field 13 14
field in tuple 22 12 14
array 34 35 38
tuple write 4 50 6 7
field write 11 120 13 140 17
OUT

for mode in dev rel; do
    dir="${WORK}/nested-access-${mode}"
    new_project "${dir}"
    printf '%s\n' "${PROGRAM}" > "${dir}/src/main.spp"
    if ! build_project "nested-access [${mode}]" "${dir}" "${mode}"; then
        failures=$((failures + 1))
        continue
    fi
    run_exe "${EXE}" "${dir}/run.log"
    diff -u --label want --label got <(printf '%s\n' "${WANT}") "${dir}/run.log" > "${dir}/run.diff"
    if (( RC != 0 )) || [[ -s "${dir}/run.diff" ]]; then
        fail "nested-access [${mode}]: a chained access read or wrote the wrong element (exit ${RC})" "${dir}/run.diff"
    else
        ok "nested-access [${mode}]"
    fi
done

finish

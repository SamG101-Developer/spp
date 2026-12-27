#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check of evaluation order, at dev and rel:
#   - a chain of comparisons ("a < b < c") runs left to right, each operand once, and only as far as it is true, as
#     the "and" of its pairs it means; a comparison's fold (".. < t") is the same chain. The middle operands were all
#     run before the chain, so the order was wrong and nothing was skipped; a fold of three elements stopped the
#     compiler.
#   - an assignment runs its value before its place, "=" and "op=" alike ("op=" ran the place first, as the method
#     call "place.add_assign(value)" it is); so a value that grows the "Vec" whose element it is added to leaves the
#     element written, not the freed buffer.
#   - a call's fold ("f(t(), x())..") runs its receiver and arguments once, in order, before its calls; so does what an
#     array argument holds, which ran once per call.
#   - a spread of a temporary ("f(x(), ..t())", "(x(), ..t())") runs where it is written. It ran before everything else.
#   - named arguments run as written ("f(c=x(), a=y())"), defaults after them. They ran in parameter order.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-evaluation-order.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' PROGRAM <<'SPP'
use std::console::println
fun n(log: &mut U32, id: U32, v: S32) -> S32 {
    log@ = log@ * 10_u32 + id
    ret v
}
fun two(log: &mut U32, id: U32, v: S32) -> (S32, S32) {
    log@ = log@ * 10_u32 + id
    ret (v, v + 1_s32)
}
fun add3(a: S32, b: S32, c: S32) -> S32 { ret a * 100_s32 + b * 10_s32 + c }
fun add5(a: S32, b: S32, c: S32, d: S32, e: S32) -> S32 { ret add3(a, b, c) * 100_s32 + d * 10_s32 + e }
fun refs(a: S32, b: &S32, c: &S32) -> S32 { ret add3(a, b@, c@) }
fun many(..xs: S32) -> S32 { ret .. + xs }
fun idx(log: &mut U32, id: U32, v: USize) -> USize {
    log@ = log@ * 10_u32 + id
    ret v
}
fun val(log: &mut U32, id: U32, v: U32) -> U32 {
    log@ = log@ * 10_u32 + id
    ret v
}
fun first(a: S32, b: S32) -> S32 { ret a + b }
fun first_of(a: S32, b: [S32; 2_uz]) -> S32 { ret a + b[1_uz]@ }
fun main() -> Void {
    let mut log = 0_u32
    let r = n(&mut log, 1_u32, 1_s32) < n(&mut log, 2_u32, 2_s32) < n(&mut log, 3_u32, 3_s32)
    println("{} {}", r, log)
    log = 0_u32
    let r2 = n(&mut log, 1_u32, 5_s32) < n(&mut log, 2_u32, 2_s32) < n(&mut log, 3_u32, 3_s32) < n(&mut log, 4_u32, 9_s32)
    println("{} {}", r2, log)
    log = 0_u32
    let r3 = n(&mut log, 1_u32, 1_s32) < n(&mut log, 2_u32, 2_s32) < n(&mut log, 3_u32, 0_s32) < n(&mut log, 4_u32, 9_s32)
    println("{} {}", r3, log)
    let a = 1_u32
    let b = 2_u32
    println("{} {}", a < b <= b, b < a < b)
    let t = (1_u32, 2_u32, 3_u32)
    let up = .. < t
    let down = .. > t
    println("{} {}", up, down)
    log = 0_u32
    let mut arr = [0_u32; 4_uz]
    arr[mut idx(&mut log, 1_u32, 2_uz)]@ = val(&mut log, 2_u32, 9_u32)
    println("{}", log)
    log = 0_u32
    arr[mut idx(&mut log, 1_u32, 2_uz)]@ += val(&mut log, 2_u32, 1_u32)
    println("{} {}", log, arr[2_uz]@)
    log = 0_u32
    let f1 = first((n(&mut log, 1_u32, 7_s32), 8_s32, 9_s32), n(&mut log, 2_u32, 1_s32))..
    println("{} {} {} {}", f1.0, f1.1, f1.2, log)
    log = 0_u32
    let f2 = first_of((7_s32, 8_s32), [n(&mut log, 1_u32, 1_s32), n(&mut log, 2_u32, 2_s32)])..
    println("{} {} {}", f2.0, f2.1, log)
    log = 0_u32
    let f3 = first_of((7_s32, 8_s32), [n(&mut log, 1_u32, 3_s32); 2_uz])..
    println("{} {} {}", f3.0, f3.1, log)
    let mut v = Vec[U64]()
    v.append(40_u64)
    v[mut 0_uz]@ += {
        let mut i = 0_u64
        loop i < 1000_u64 {
            v.append(i)
            i += 1_u64
        }
        2_u64
    }
    println("{} {}", v[0_uz]@, v.len())
    log = 0_u32
    println("{}", add3(n(&mut log, 1_u32, 1_s32), ..two(&mut log, 2_u32, 2_s32)))
    println("{}", log)
    log = 0_u32
    let s1 = add5(..two(&mut log, 1_u32, 1_s32), n(&mut log, 2_u32, 3_s32), ..two(&mut log, 3_u32, 4_s32))
    println("{} {}", s1, log)
    log = 0_u32
    let s2 = refs(n(&mut log, 1_u32, 1_s32), &..two(&mut log, 2_u32, 2_s32))
    println("{} {}", s2, log)
    log = 0_u32
    let s3 = many(n(&mut log, 1_u32, 1_s32), ..two(&mut log, 2_u32, 2_s32))
    println("{} {}", s3, log)
    log = 0_u32
    let s4 = (n(&mut log, 1_u32, 1_s32), ..two(&mut log, 2_u32, 2_s32), n(&mut log, 3_u32, 4_s32))
    println("{} {} {} {} {}", s4.0, s4.1, s4.2, s4.3, log)
    log = 0_u32
    let k1 = add3(c=n(&mut log, 1_u32, 3_s32), b=n(&mut log, 2_u32, 2_s32), a=n(&mut log, 3_u32, 1_s32))
    println("{} {}", k1, log)
    log = 0_u32
    let k2 = add3(n(&mut log, 1_u32, 1_s32), c=n(&mut log, 2_u32, 3_s32), b=n(&mut log, 3_u32, 2_s32))
    println("{} {}", k2, log)
}
SPP

read -r -d '' WANT <<'OUT'
true 123
false 12
false 123
true false
true false
21
21 10
8 9 10 12
9 10 12
10 11 1
42 1001
123
12
12345 123
123 12
6 12
1 2 3 4 123
123 123
123 123
OUT

for mode in dev rel; do
    dir="${WORK}/evaluation-order-${mode}"
    new_project "${dir}"
    printf '%s\n' "${PROGRAM}" > "${dir}/src/main.spp"
    if ! build_project "evaluation-order [${mode}]" "${dir}" "${mode}"; then
        failures=$((failures + 1))
        continue
    fi
    run_exe "${EXE}" "${dir}/run.log"
    diff -u --label want --label got <(printf '%s\n' "${WANT}") "${dir}/run.log" > "${dir}/run.diff"
    if (( RC != 0 )) || [[ -s "${dir}/run.diff" ]]; then
        fail "evaluation-order [${mode}]: an operand ran out of order (exit ${RC})" "${dir}/run.diff"
    else
        ok "evaluation-order [${mode}]"
    fi
done

finish

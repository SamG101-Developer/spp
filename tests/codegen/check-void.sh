#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check of "Void" as a zero-sized type, at dev and rel: it lowers to "{}", so an array or vector of them keeps
# its length and iterates once per element, a closure that captures one by move runs, and a generator of them yields
# once per "gen". Each made an llvm "void" value (an array of "void", a stripped intrinsic parameter read by position,
# a "void" closure environment field, a "void" yield slot) and stopped the compiler. A "Void" argument between others
# leaves each of them with its own parameter.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-void.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' PROGRAM <<'SPP'
use std::console::println
fun v() -> Void { }
cor g() -> Gen[Void] {
    gen v()
    gen v()
}
fun placed(a: S32, x: Void, b: S32, ..cs: S32) -> S32 { ret a * 100_s32 + b * 10_s32 + cs.0 }
fun main() -> Void {
    let a = [v(), v(), v()]
    let a_len = a.len()
    let mut n = 0_uz
    loop x in a.iter_mov() { n += 1_uz }
    println("{} {}", a_len, n)
    let mut xs = Vec[Void]()
    xs.append(v())
    xs.append(v())
    let len = xs.len()
    let mut m = 0_uz
    loop x in xs.iter_mov() { m += 1_uz }
    println("{} {}", len, m)
    let x = v()
    let c = |caps x| x
    let y = c()
    println("closure")
    let mut k = 0_uz
    loop z in g() { k += 1_uz }
    println("{}", k)
    let p = placed(1_s32, v(), 2_s32, 3_s32)
    println("{}", p)
}
SPP

read -r -d '' WANT <<'OUT'
3 3
2 2
closure
2
123
OUT

for mode in dev rel; do
    dir="${WORK}/void-${mode}"
    new_project "${dir}"
    printf '%s\n' "${PROGRAM}" > "${dir}/src/main.spp"
    if ! build_project "void [${mode}]" "${dir}" "${mode}"; then
        failures=$((failures + 1))
        continue
    fi
    run_exe "${EXE}" "${dir}/run.log"
    diff -u --label want --label got <(printf '%s\n' "${WANT}") "${dir}/run.log" > "${dir}/run.diff"
    if (( RC != 0 )) || [[ -s "${dir}/run.diff" ]]; then
        fail "void [${mode}]: a Void value went missing or was counted wrong (exit ${RC})" "${dir}/run.diff"
    else
        ok "void [${mode}]"
    fi
done

finish

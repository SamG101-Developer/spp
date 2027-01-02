#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check that a comp generic argument naming a "cmp" constant is the constant's value, at dev and rel: the
# instance it makes reads its parameter back as that value, and is the instance a literal of the value makes. A
# constant is named directly, through its namespace from another module, and inside a comp expression, and one is
# declared from another. Another module's constants and function are imported with "use", one of a type only its
# module declares (open bug 47: the import's type was spelled before the alias it named was resolved). The unit tests
# only build, so a parameter read back as zero is only seen by running it (open bug 46: the constant was keyed by its
# spelling, and its instance emitted the parameter as zero). An array or a tuple is read back at any depth as its
# parameter's type: an identity says what the elements are, not what they are held as, so "[None, Some(val=5)]" was an
# array of "None" (open bug 80).
#
#   tests/codegen/check-comp-args.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' OTHER <<'SPP'
!public
cmp kk: S32 = 7

!public
cmp kj: S32 = kk + 1

!public
type Num = U64

!public
cmp kn: Num = 9_u64

!public
fun twice(x: S32) -> S32 { ret x * 2 }
SPP

read -r -d '' PROGRAM <<'SPP'
use other::m::kk
use other::m::kn
use other::m::kj
use other::m::twice

cmp k: S32 = 5

cmp k2: S32 = k * 2

fun with_cmp[cmp n: S32]() -> S32 { ret n }

fun show(v: S32) -> Void {
    let s = Str::from(v)
    std::console::println(&s)
    std::mem::ops::drop(s)
}

cmp opts: [Opt[S32]; 2_uz] = [None, Some(val=4)]
cmp nested: [[Opt[S32]; 2_uz]; 2_uz] = [opts, opts]

cls Holder {
    !public os: [Opt[S32]; 2_uz]
}

cmp held: Holder = Holder(os=opts)

fun show_opt(o: Opt[S32]) -> Void {
    case o of {
        is Some(val) { show(val) }
        else { show(-1) }
    }
}

fun show_opts[cmp n: [Opt[S32]; 2_uz]]() -> Void {
    let x = n
    show_opt(x.0)
    show_opt(x.1)
}

fun show_pairs[cmp n: [(Opt[S32], S32); 2_uz]]() -> Void {
    let x = n
    let a = x.0
    let b = x.1
    show_opt(a.0)
    show_opt(b.0)
}

fun show_nested[cmp n: [[Opt[S32]; 2_uz]; 2_uz]]() -> Void {
    let x = n
    let b = x.1
    show_opt(b.0)
    show_opt(b.1)
}

fun show_held[cmp h: Holder]() -> Void {
    let x = h.os
    show_opt(x.0)
    show_opt(x.1)
}

cls Early[cmp n: [Opt[S32]; 2_uz]] { }

sup [cmp n: [Opt[S32]; 2_uz]] Early[n] {
    !public
    fun second(&self) -> Void {
        let x = n
        show_opt(x.1)
    }
}

fun of_early(e: &Early[[None, Some(val=3)]]) -> Void { e.second() }

fun main() -> Void {
    show(with_cmp[k]())
    show(with_cmp[5]())
    show(with_cmp[k2]())
    show(with_cmp[other::m::kk]())
    show(with_cmp[other::m::kj]())
    show(with_cmp[k + 1]())
    show(with_cmp[k2 + k]())
    show(kk)
    show(with_cmp[kj]())
    show(twice(21))
    let n: U64 = kn
    let s = Str::from(n)
    std::console::println(&s)
    std::mem::ops::drop(s)
    show_opts[[None, Some(val=5)]]()
    show_opts[opts]()
    show_pairs[[(None, 1), (Some(val=6), 2)]]()
    show_nested[nested]()
    show_held[held]()
    let early = Early[[None, Some(val=3)]]()
    of_early(&early)
}
SPP

read -r -d '' WANT <<'OUT'
5
5
10
7
8
6
15
7
8
42
9
-1
5
-1
4
-1
6
-1
4
-1
4
3
OUT

for mode in dev rel; do
    dir="${WORK}/comp-${mode}/comp"
    new_project "${dir}"
    mkdir -p "${dir}/src/other"
    printf '%s\n' "${OTHER}" > "${dir}/src/other/m.spp"
    printf '%s\n' "${PROGRAM}" > "${dir}/src/main.spp"
    if ! build_project "comp args [${mode}]" "${dir}" "${mode}"; then
        failures=$((failures + 1))
        continue
    fi
    run_exe "${EXE}" "${dir}/run.log"
    diff -u --label want --label got <(printf '%s\n' "${WANT}") "${dir}/run.log" > "${dir}/run.diff"
    same=$?
    instances="$(grep -c 'define .*with_cmp\[n=5_s32\]' "$(dirname "${OBJ}")/main.ll")"
    if (( RC != 0 || same != 0 )); then
        fail "comp args [${mode}]: read back the wrong values (exit ${RC})" "${dir}/run.diff"
    elif [[ "${instances}" != 1 ]]; then
        fail "comp args [${mode}]: ${instances} instances named n=5_s32 for \"with_cmp[k]\" and \"with_cmp[5]\""
    else
        ok "comp args [${mode}]"
    fi
done

finish

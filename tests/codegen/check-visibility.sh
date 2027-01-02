#!/usr/bin/env bash
# platforms: linux macos windows

# Visibility across modules, which the unit tests cannot see: each builds one module, and std has no private class. A
# project with a second module ("other::m") declaring a private and a public class names each from "main" in a body, a
# parameter, a return type, a generic argument and an attribute: the private class is an access violation (E83) in
# every one, the public class builds, and the private class builds where it is declared. The same for its aliases and its
# constants, the constant as a value in a signature's type. A private one must also build from inside "other::m".
# What "other::m" imports from a third module is its own: named from "main" it is E140, and "other::m" can name it by
# its full path, in a program that must run (its call once crashed). A module that declares a constant of its own under
# an imported one's name reads its own, which once crashed the compiler.
#
#   tests/codegen/check-visibility.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' THIRD <<'SPP'
!public fun lent() -> U32 { ret 4_u32 }
!public cmp lent_n: U32 = 3_u32
SPP

read -r -d '' OTHER <<'SPP'
use third::m::lent
use third::m::lent_n

cls Hidden {
    a: U64
}

sup Hidden {
    fun keep(h: Hidden) -> Hidden { ret h }
}

fun local(h: Hidden) -> Hidden { ret h }

!public
cls Shown {
    !public a: U64
}

type HiddenAlias = Shown
!public type ShownAlias = Shown

cmp hidden_n: U32 = 4_u32
!public cmp shown_n: U32 = 4_u32

!public cls Sized[cmp n: U32] { }
fun inside(a: HiddenAlias, b: Sized[hidden_n]) -> Void { std::mem::ops::drop(a) }
!public fun by_path() -> U32 { ret other::m::lent() + other::m::lent_n }
SPP

# One case: "main" built beside "other::m", expected to build ("ok"), to build and run ("runs"), or
# to fail with an error ("E83", "E140").
check() {
    local name="$1" want="$2" main="$3"
    local dir="${WORK}/vis-${RANDOM}/vis"
    new_project "${dir}"
    mkdir -p "${dir}/src/other" "${dir}/src/third"
    printf '%s\n' "${THIRD}" > "${dir}/src/third/m.spp"
    printf '%s\n' "${OTHER}" > "${dir}/src/other/m.spp"
    printf '%s\n' "${main}" > "${dir}/src/main.spp"

    if [[ "${want}" == runs ]]; then
        build_project "${name}" "${dir}" dev || { failures=$((failures + 1)); return; }
        run_exe "${EXE}" "${dir}/run.log"
        if (( RC == 0 )); then ok "${name}"; else fail "${name}: exited ${RC}" "${dir}/run.log"; fi
        return
    fi

    (cd "${dir}" && "${SPP}" build -m dev > "${dir}/build.log" 2>&1)
    local rc=$?
    tr '\r' '\n' < "${dir}/build.log" | sed 's/\x1b\[[0-9;]*m//g' > "${dir}/plain.log"
    if [[ "${want}" == ok ]] && (( rc == 0 )); then
        ok "${name}"
    elif [[ "${want}" == E* ]] && (( rc != 0 )) && grep -q "^${want}:" "${dir}/plain.log"; then
        ok "${name}"
    else
        fail "${name}: wanted ${want}, build exited ${rc}" "${dir}/plain.log"
    fi
}

check "private class in a body" E83 'fun main() -> Void {
    let t = other::m::Hidden(a=1_u64)
    std::mem::ops::drop(t)
}'

check "private class as a parameter type" E83 'fun f(t: other::m::Hidden) -> Void { std::mem::ops::drop(t) }
fun main() -> Void { }'

check "private class as a return type" E83 'fun f() -> other::m::Hidden { ret other::m::Hidden(a=1_u64) }
fun main() -> Void { }'

check "private class as a generic argument" E83 'fun f(v: std::vector::Vec[other::m::Hidden]) -> Void {
    std::mem::ops::drop(v)
}
fun main() -> Void { }'

check "private class as an attribute type" E83 'cls Holder {
    h: other::m::Hidden
}
fun main() -> Void { }'

check "public class as a parameter type" ok 'fun f(t: other::m::Shown) -> Void { std::mem::ops::drop(t) }
fun main() -> Void { }'

check "public class as an attribute type" ok 'cls Holder {
    h: other::m::Shown
}
fun main() -> Void { }'

check "private alias as a parameter type" E83 'fun f(t: other::m::HiddenAlias) -> Void { std::mem::ops::drop(t) }
fun main() -> Void { }'

check "private alias as an alias target" E83 'type Mine = other::m::HiddenAlias
fun main() -> Void { }'

check "public alias as a parameter type" ok 'fun f(t: other::m::ShownAlias) -> Void { std::mem::ops::drop(t) }
fun main() -> Void { }'

# Todo: the private "other::m::hidden_n" here is accepted, in a body too (open bug 114).
check "public constant in a parameter type" ok 'fun f(t: other::m::Sized[other::m::shown_n]) -> Void { }
fun main() -> Void { }'

check "private class used where it is declared" ok 'fun main() -> Void { }'

check "use of an imported function" E140 'use other::m::lent
fun main() -> Void { }'

check "use of an imported constant" E140 'use other::m::lent_n
fun main() -> Void { }'

check "path to an imported function" E140 'fun main() -> Void { let x = other::m::lent() }'

check "path to an imported constant" E140 'fun main() -> Void { let x = other::m::lent_n }'

check "own import by its full path" runs 'fun main() -> Void {
    case other::m::by_path() != 7_u32 { std::abort::abort("wrong value") }
}'

check "constant declared under an imported name" runs 'use other::m::shown_n
cmp early: U32 = shown_n + 1_u32
fun main() -> Void {
    case early != 10_u32 or shown_n != 9_u32 { std::abort::abort("wrong value") }
    case other::m::shown_n != 4_u32 { std::abort::abort("wrong value") }
}
cmp shown_n: U32 = 9_u32'

check "imported constant" runs 'use other::m::shown_n
cmp twice: U32 = shown_n + shown_n
cmp many: Arr[U32, 2_uz] = [shown_n; 2_uz]
fun main() -> Void {
    let n = shown_n
    case n != 4_u32 or twice != 8_u32 or many[1_uz] != 4_u32 { std::abort::abort("wrong value") }
}'

finish

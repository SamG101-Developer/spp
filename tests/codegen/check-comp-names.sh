#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check that a comp value written in a signature's type is told apart by what its names mean, not by its
# text: modules "a" and "b" write the same text in the same place, and each has declarations of its own behind it. One
# value for both gave "b" the value of "a" with no error (open bugs 153 and 154), and for an array the wrong length,
# so its bounds check passed a read past the end. The unit tests build one module, so only a run of two sees it.
# Asserts, at dev and rel:
#   - each module's function reads its own value: a function named through a namespace ("x::h"), and a constant of a
#     type a block renames, of one made from that name, and of one renamed with a parameter;
#   - a function imported with "use" and the same one by its path are one value while its argument is open (bug 155);
#   - reading the fifth element of the two "b" is given stops the program, after "a" read the fifth of its five.
#
#   tests/codegen/check-comp-names.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' MAIN <<'SPP'
use a::x::h

!public
cls Box[cmp n: U32] { }

sup [cmp n: U32] Box[n] {
    !public
    fun v(&self) -> U32 { ret n }
}

fun by_path[cmp k: U32](b: Box[a::x::h(k)]) -> Void { std::console::println("path {}", b.v()) }

fun by_import[cmp k: U32](b: Box[h(k)]) -> Void { by_path[k](b) }

fun main() -> Void {
    by_import[6_u32](main::Box[7_u32]())
    a::m::by_call(main::Box[4_u32]())
    b::m::by_call(main::Box[5_u32]())
    a::m::by_alias(main::Box[1_u32]())
    b::m::by_alias(main::Box[2_u32]())
    a::m::by_made(main::Box[11_u32]())
    b::m::by_made(main::Box[12_u32]())
    a::m::by_generic(main::Box[11_u32]())
    b::m::by_generic(main::Box[12_u32]())
}
SPP

# "@M@" is the module, "@N@" what sets its values apart from the other's.
read -r -d '' MODULE <<'SPP'
cls A { }
sup A { !public cmp size: U32 = @N@_u32 }

cls Q[T] { }
sup [T] Q[T] { !public cmp size: U32 = 1@N@_u32 }

!public
fun by_call(b: main::Box[x::h(3_u32)]) -> Void { std::console::println("@M@ call {}", b.v()) }

!public
fun by_alias(b: main::Box[{ type X = A
    X::size }]) -> Void { std::console::println("@M@ alias {}", b.v()) }

!public
fun by_made(b: main::Box[{ type X = A
    Q[X]::size }]) -> Void { std::console::println("@M@ made {}", b.v()) }

!public
fun by_generic(b: main::Box[{ type X[T] = Q[T]
    X[A]::size }]) -> Void { std::console::println("@M@ generic {}", b.v()) }
SPP

read -r -d '' WANT <<'OUT'
path 7
a call 4
b call 5
a alias 1
b alias 2
a made 11
b made 12
a generic 11
b generic 12
OUT

# "file" from "text", as module "name" with the value "n".
write_module() {
    local file="$1" text="$2" name="$3" n="$4"
    mkdir -p "$(dirname "${file}")"
    printf '%s\n' "${text}" | sed -e "s/@M@/${name}/g" -e "s/@N@/${n}/g" > "${file}"
}

for mode in dev rel; do
    dir="${WORK}/values-${mode}/names"
    new_project "${dir}"
    printf '%s\n' "${MAIN}" > "${dir}/src/main.spp"
    for at in a:1 b:2; do
        write_module "${dir}/src/${at%:*}/m.spp" "${MODULE}" "${at%:*}" "${at#*:}"
        write_module "${dir}/src/${at%:*}/x.spp" '!public cmp fun h(k: U32) -> U32 { ret k + @N@_u32 }' \
            "${at%:*}" "${at#*:}"
    done
    if ! build_project "comp names [${mode}]" "${dir}" "${mode}"; then
        failures=$((failures + 1))
    else
        run_exe "${EXE}" "${dir}/run.log"
        if (( RC == 0 )) && diff -u --label want --label got <(printf '%s\n' "${WANT}") "${dir}/run.log" \
            > "${dir}/run.diff"; then
            ok "comp names [${mode}]"
        else
            fail "comp names [${mode}]: a module read the other's value (exit ${RC})" "${dir}/run.diff"
        fi
    fi

    dir="${WORK}/array-${mode}/length"
    new_project "${dir}"
    cat > "${dir}/src/main.spp" <<'SPP'
fun main() -> Void {
    a::m::fifth([1_u32, 2_u32, 3_u32, 4_u32, 5_u32])
    b::m::fifth([1_u32, 2_u32])
}
SPP
    for at in a:5 b:2; do
        write_module "${dir}/src/${at%:*}/x.spp" '!public cmp fun h() -> USize { ret @N@_uz }' "${at%:*}" "${at#*:}"
        write_module "${dir}/src/${at%:*}/m.spp" '!public
fun fifth(b: [U32; x::h()]) -> Void {
    std::console::println("@M@ of {}", b.len())
    std::console::println("@M@ {}", b[std::hints::black_box(4_uz)]@)
}' "${at%:*}" "${at#*:}"
    done
    if ! build_project "array length [${mode}]" "${dir}" "${mode}"; then
        failures=$((failures + 1))
        continue
    fi
    run_exe "${EXE}" "${dir}/run.log"
    if (( RC == 134 )) && grep -qx "a 5" "${dir}/run.log" && grep -qx "b of 2" "${dir}/run.log" \
        && grep -qF "index 4 out of bounds for length 2" "${dir}/run.log"; then
        ok "array length [${mode}]"
    else
        fail "array length [${mode}]: the read past the end was not stopped (exit ${RC})" "${dir}/run.log"
    fi
done

finish

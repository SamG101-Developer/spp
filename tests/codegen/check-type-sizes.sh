#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check that "size_of" and "align_of" are what a class is laid out as. They are worked out apart from the
# llvm type ("codegen::SizeOf"), which every allocation goes by, so one too small writes past its buffer: a "Vec" of
# four "!ffi" classes wrote 96 bytes into 64. Asserts, at dev and rel, at run time and for a "cmp":
#   - a class keeping its fields as written ("!ffi", "!conv("C")") measures with the padding that leaves, generic or
#     not, and inside an array, a tuple, a variant and another class; one laid out the s++ way without it;
#   - a class superimposing a "Gen" or a "Fun*" type measures with the pointers that gives it;
#   - a "Vec" of each keeps to its own buffer: the one beside it is as it was.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-type-sizes.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' PROGRAM <<'EOF'
use std::mem::ops::size_of
use std::mem::ops::align_of

!ffi
cls Ffi {
    !public a: U8
    !public b: U64
    !public c: U8
}

!conv("C")
cls InOrder[T] {
    !public a: U8
    !public b: T
    !public c: U8
}

cls Sorted {
    !public a: U8
    !public b: U64
    !public c: U8
}

cls Outer {
    !public f: Ffi
    !public d: U8
}

cls Yields { }
sup Yields ext Gen[S32] { }

cls YieldsMore { !public a: U8 }
sup YieldsMore ext Gen[S32] { }

cls Calls { !public a: U64 }
sup Calls ext FunMov[(S32,), Void] { }

cmp at_comp_time: USize = size_of[Ffi]()
cmp yields_at_comp_time: USize = size_of[Yields]()

fun show[T](name: &StrView) -> Void {
    std::console::print(name)
    std::console::println(" {} {}", size_of[T](), align_of[T]())
}

fun fill[T: Copy](value: T) -> Void {
    let mut items = Vec[T]::new_with_capacity(4_uz)
    let mut beside = Vec[U64]::new_with_capacity(8_uz)
    let mut i = 0_uz
    loop i < 8_uz {
        beside.append(7_u64)
        i += 1_uz
    }
    i = 0_uz
    loop i < 4_uz {
        items.append(value)
        i += 1_uz
    }
    let mut sum = 0_u64
    i = 0_uz
    loop i < 8_uz {
        sum += beside[i]@
        i += 1_uz
    }
    std::console::println("beside {}", sum)
}

sup Ffi ext Copy { }
sup [T: Copy] InOrder[T] ext Copy { }
sup Sorted ext Copy { }

fun main() -> Void {
    show[Ffi]("ffi")
    show[InOrder[U32]]("in order u32")
    show[InOrder[U64]]("in order u64")
    show[Sorted]("sorted")
    show[[Ffi; 3_uz]]("array")
    show[(U8, Ffi)]("tuple")
    show[Ffi or Bool]("variant")
    show[Outer]("outer")
    show[Yields]("gen")
    show[YieldsMore]("gen and a field")
    show[Calls]("fun and a field")
    std::console::println("cmp {} {}", at_comp_time, yields_at_comp_time)
    fill(Ffi(a=1_u8, b=2_u64, c=3_u8))
    fill(InOrder[U64](a=1_u8, b=2_u64, c=3_u8))
    fill(Sorted(a=1_u8, b=2_u64, c=3_u8))
}
EOF

read -r -d '' WANT <<'EOF'
ffi 24 8
in order u32 12 4
in order u64 24 8
sorted 16 8
array 72 8
tuple 32 8
variant 32 8
outer 32 8
gen 8 8
gen and a field 16 8
fun and a field 24 8
cmp 24 8
beside 56
beside 56
beside 56
EOF

for mode in dev rel; do
    dir="${WORK}/type-sizes-${mode}"
    new_project "${dir}"
    printf '%s\n' "${PROGRAM}" > "${dir}/src/main.spp"
    build_project "type sizes [${mode}]" "${dir}" "${mode}" || { failures=$((failures + 1)); continue; }
    run_exe "${EXE}" "${dir}/run.log"
    grep -v '^  #[0-9]' "${dir}/run.log" > "${dir}/got.log"
    diff -u --label want --label got <(printf '%s\n' "${WANT}") "${dir}/got.log" > "${dir}/run.diff"
    if (( RC != 0 )) || [[ -s "${dir}/run.diff" ]]; then
        fail "type sizes [${mode}]: measured apart from the layout (exit ${RC})" "${dir}/run.diff"
    else
        ok "type sizes [${mode}]"
    fi
done

finish

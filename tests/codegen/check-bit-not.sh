#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check of the unary "~" (bitwise not). Builds a scratch project at
# rel and asserts:
#   - "~" gives the complement for signed and unsigned integers and "Bool", in
#     an expression with binary operators, and a user type's "bit_not";
#   - in the optimised lto.ll, "~x" on an integer or a "Bool" is one
#     "xor <x>, -1" ("true" for an "i1"), the "bit_not" call inlined away.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-bit-not.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

dir="${WORK}/bitnot"
new_project "${dir}"
cat > "${dir}/src/main.spp" <<'EOF'
use std::llvm::no_inline

cls Mask { !public bits: U8 }

sup Mask ext std::ops::bit_not::BitNot {
    fun bit_not(self) -> Mask {
        ret Mask(bits=~self.bits)
    }
}

!no_inline
fun flip_u32(x: U32) -> U32 {
    ret ~x
}

!no_inline
fun flip_s16(x: S16) -> S16 {
    ret ~x
}

!no_inline
fun flip_bool(b: Bool) -> Bool {
    ret ~b
}

!no_inline
fun clear_bits(a: U64, b: U64) -> U64 {
    ret a & ~b
}

fun check(ok: Bool, what: &StrView) -> Void {
    case ok.not {
        std::console::println(what)
        std::process::exit_checked(1)
    }
}

fun main() -> Void {
    check(flip_u32(std::hints::black_box(5_u32)) == 4294967290_u32, "u32")
    check(flip_s16(std::hints::black_box(5_s16)) == -6_s16, "s16")
    check(flip_bool(std::hints::black_box(true)) == false, "bool")
    check(clear_bits(std::hints::black_box(0xff_u64), std::hints::black_box(0x0f_u64)) == 0xf0_u64, "and-not")
    check((~Mask(bits=std::hints::black_box(0x0f_u8))).bits == 0xf0_u8, "user type")
    std::console::println("ok")
}
EOF

# The body of "fn" in the optimised module, one instruction a line.
body_of() {
    local fn="$1" ir="$2"
    awk -v fn="${fn}" '$0 ~ "^define .*::" fn "\\$" { on = 1; next } on && /^}/ { on = 0 } on { print }' "${ir}"
}

# "fn"'s body holds one "xor <ty> %x, <all ones>" and no call.
expect_xor() {
    local fn="$1" ty="$2" ones="$3" ir="$4" body
    body="$(body_of "${fn}" "${ir}")"
    if [[ -z "${body}" ]]; then
        fail "${fn}: no definition in the optimised module"
    elif grep -q 'call ' <<< "${body}"; then
        fail "${fn}: a call was left in the body: $(grep 'call ' <<< "${body}" | head -1)"
    elif [[ "$(grep -cE "= xor ${ty} %[^,]+, ${ones}(,|\$)" <<< "${body}")" != 1 ]]; then
        fail "${fn}: expected one \"xor ${ty} %x, ${ones}\", got: $(tr '\n' ';' <<< "${body}")"
    else
        ok "${fn}: \"~\" is one \"xor ${ty} %x, ${ones}\""
    fi
}

if build_project "bitnot" "${dir}" rel; then
    run_exe "${EXE}" "${dir}/run.log"
    if (( RC != 0 )) || ! grep -qx "ok" "${dir}/run.log"; then
        fail "bitnot: \"~\" gave the wrong value (exit ${RC})" "${dir}/run.log"
    else
        ok "bitnot: \"~\" complements integers, \"Bool\" and a user type"
    fi

    ir="$(find "${dir}/out" -type f -path "*/rel/llvm/lto.ll" | head -1)"
    expect_xor flip_u32 i32 -1 "${ir}"
    expect_xor flip_s16 i16 -1 "${ir}"
    expect_xor flip_bool i1 true "${ir}"
    expect_xor clear_bits i64 -1 "${ir}"
else
    failures=$((failures + 1))
fi

finish

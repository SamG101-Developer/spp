#!/usr/bin/env bash
# platforms: linux macos windows

# A generator a coroutine makes owns its frame wherever it goes: two from one call site, yielded out and kept past the
# coroutine that made them, each resume their own state. With "CoroElideSafe" on the call, rel builds put both frames
# in one slot of the maker's frame (102/104 read as 104/0). The other shapes - a function or a coroutine looping over
# a generator, "gen with" - keep their frames elided by llvm's own proof, and print the same in both modes.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-coroutine-frames.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' PROGRAM <<'SPP'
use std::console::println

cor inner(n: U64) -> Gen[U64] {
    gen n
    gen n + 100_u64
}

!std::llvm::no_inline
fun plain_loop() -> U64 {
    let mut t = 0_u64
    loop v in inner(1_u64) { t = t + v }
    ret t
}

cor cor_loop() -> Gen[U64] {
    let mut t = 0_u64
    loop v in inner(2_u64) { t = t + v }
    gen t
}

cor cor_delegate() -> Gen[U64] {
    gen with inner(3_u64)
}

cor maker() -> Gen[Gen[U64]] {
    let mut i = 1_u64
    loop i < 3_u64 {
        gen inner(i)
        i = i + 1_u64
    }
}

!std::llvm::no_inline
fun drain(g: Gen[U64]) -> U64 {
    let mut t = 0_u64
    loop v in g { t = t + v }
    ret t
}

fun main() -> Void {
    println("{}", plain_loop())
    println("{}", drain(cor_loop()))
    println("{}", drain(cor_delegate()))
    let mut gens = Vec[Gen[U64]]::new()
    loop g in maker() { gens.append(g) }
    loop g in gens.iter_mov() { println("{}", drain(g)) }
}
SPP

read -r -d '' WANT <<'OUT'
102
104
106
102
104
OUT

for mode in dev rel; do
    dir="${WORK}/coroutine-frames-${mode}"
    new_project "${dir}"
    printf '%s\n' "${PROGRAM}" > "${dir}/src/main.spp"
    if ! build_project "coroutine-frames [${mode}]" "${dir}" "${mode}"; then
        failures=$((failures + 1))
        continue
    fi
    run_exe "${EXE}" "${dir}/run.log"
    if (( RC != 0 )) || [[ "$(cat "${dir}/run.log")" != "${WANT}" ]]; then
        fail "coroutine-frames [${mode}]: generators from one call site shared a frame (exit ${RC})" "${dir}/run.log"
    else
        ok "coroutine-frames [${mode}]"
    fi
done

finish

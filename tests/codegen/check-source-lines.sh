#!/usr/bin/env bash
# platforms: linux macos

# End-to-end check that a crash report names the source lines of its frames, from the table built out of the object's
# debug info (llvm_lines), on each platform whose object format has its own way through it. "check-debug-info.sh" reads
# more of the same, with tools only Linux has. A program aborts two calls deep, in two functions kept out of line; at
# dev and rel the report gives the line of the abort's call and of each call above it.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-source-lines.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

for mode in dev rel; do
    dir="${WORK}/${mode}/sourcelines"
    new_project "${dir}"
    cat > "${dir}/src/main.spp" <<'SPP'
use std::hints::black_box
use std::llvm::no_inline

!no_inline
fun inner(n: U32) -> U32 {
  std::debug::assert(n == 0_u32, "stop here")
  ret black_box(n) + 1_u32
}

!no_inline
fun outer(n: U32) -> U32 {
  ret inner(n) + 2_u32
}

fun main() -> Void {
  let x = black_box(outer(black_box(3_u32)))
}
SPP
    build_project "source lines ${mode}" "${dir}" "${mode}" || { failures=$((failures + 1)); continue; }
    run_exe "${EXE}" "${WORK}/${mode}.log"
    missing=""
    for line in 6 12 16; do
        grep -qF "at src/main.spp:${line}:" "${WORK}/${mode}.log" || missing+=" ${line}"
    done
    if [[ -z "${missing}" ]]; then
        ok "${mode}: the report names lines 6, 12 and 16"
    else
        fail "${mode}: the report does not name line(s)${missing}" "${WORK}/${mode}.log"
    fi
done
finish

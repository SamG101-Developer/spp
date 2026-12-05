#!/usr/bin/env bash

# A function's LLVM declaration carries what the written function asks for, whatever kind it is, read off the dev IR:
# a "GenOnce" coroutine, generated as a plain function, keeps its inline and temperature annotations. (A variadic
# closure, once checked here for being defined C-variadic, is refused: E100.)
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-fn-decls.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' PROGRAM <<'SPP'
use std::console::println

!std::llvm::no_inline
cor once_noinline(n: S32) -> GenOnce[S32] {
    gen n * 2
}

!std::llvm::cold
cor once_cold(n: S32) -> GenOnce[S32] {
    gen n * 3
}

fun main() -> Void {
    println("{} {}", once_noinline(4), once_cold(5))
}
SPP

dir="${WORK}/fn-decls"
new_project "${dir}"
printf '%s\n' "${PROGRAM}" > "${dir}/src/main.spp"
if build_project "fn-decls [dev]" "${dir}" dev; then
    run_exe "${EXE}" "${dir}/run.log"
    if (( RC != 0 )) || [[ "$(cat "${dir}/run.log")" != "8 15" ]]; then
        fail "fn-decls: wrong result (exit ${RC})" "${dir}/run.log"
    fi
    ll="$(find "${dir}/out" -path '*/dev/llvm/main.ll' | head -1)"
    attrs_of() {
        local group
        group="$(grep -E "^define .*@\"main::$1[^\"]*\"\(" "${ll}" | grep -oE '#[0-9]+' | head -1)"
        grep -E "^attributes ${group} " "${ll}"
    }
    if ! attrs_of once_noinline | grep -qw noinline; then
        fail "fn-decls: a GenOnce coroutine lost !no_inline" "${ll}"
    else
        ok "fn-decls [GenOnce no_inline]"
    fi
    if ! attrs_of once_cold | grep -qw cold; then
        fail "fn-decls: a GenOnce coroutine lost !cold" "${ll}"
    else
        ok "fn-decls [GenOnce cold]"
    fi
else
    failures=$((failures + 1))
fi

finish

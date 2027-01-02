#!/usr/bin/env bash

# A function's LLVM declaration carries what the written function asks for, whatever kind it is, read off the dev IR:
# a "GenOnce" coroutine, generated as a "retcon.once" ramp, keeps its inline and temperature annotations. (A variadic
# closure, once checked here for being defined C-variadic, is refused: E100.) A "&" parameter is "readonly", a
# function's and a closure's alike, except where its pointee holds an "Atom" by value: "a: &Atom[S32]" and a "&" of a
# class with an "Atom" field are written through ("store"), so promising "readonly" was UB.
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

read -r -d '' PARAMS <<'SPP'
use std::console::println
use std::threading::atomic::Atom

cls Counter {
    !public n: Atom[S32]
}

!std::llvm::no_inline
fun bump(a: &Atom[S32]) -> Void {
    a.store(5)
}

!std::llvm::no_inline
fun bump_counter(c: &Counter) -> Void {
    c.n.store(6)
}

!std::llvm::no_inline
fun read(x: &S32) -> S32 {
    ret x@
}

fun main() -> Void {
    let a = Atom::new(1)
    bump(&a)
    let c = Counter(n=Atom::new(2))
    bump_counter(&c)
    let f = |x: &S32| x@ + 1
    let v = 3
    println("{} {} {} {}", a.load(), c.n.load(), read(&v), f(&v))
}
SPP

dir="${WORK}/fn-params"
new_project "${dir}"
printf '%s\n' "${PARAMS}" > "${dir}/src/main.spp"
if build_project "fn-params [dev]" "${dir}" dev; then
    run_exe "${EXE}" "${dir}/run.log"
    if (( RC != 0 )) || [[ "$(cat "${dir}/run.log")" != "5 6 3 4" ]]; then
        fail "fn-params: wrong result (exit ${RC})" "${dir}/run.log"
    fi
    ll="$(find "${dir}/out" -path '*/dev/llvm/main.ll' | head -1)"
    param_of() {
        grep -E "^define .*@\"main::$1[^\"]*\"\(" "${ll}" | grep -oE '\(.*\)' | head -1
    }
    expect_param() {
        local fn="$1" want="$2" what="$3"
        if param_of "${fn}" | grep -qw readonly; then has=yes; else has=no; fi
        if [[ "${has}" == "${want}" ]]; then ok "fn-params [${what}]"; else fail "fn-params: ${what}" "${ll}"; fi
    }
    expect_param "read" yes "a & parameter is readonly"
    expect_param "bump" no "a &Atom parameter is not readonly"
    expect_param "bump_counter" no "a & of a class holding an Atom is not readonly"
    expect_param "main::\\{closure" yes "a closure's & parameter is readonly"
else
    failures=$((failures + 1))
fi

finish

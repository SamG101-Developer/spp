#!/usr/bin/env bash

# End-to-end check that evaluating a "cmp" function at compile time leaves its body as written, at dev and rel. Each
# function is evaluated once through a "cmp" constant, then called at run time with another argument. Evaluating a
# tuple, array or repeated array literal used to write its folded elements back into the body, so the run-time call
# returned the compile-time call's values. A "cmp" object with a variant field ("Opt[S32]" given "Some(val=5)") is read
# at run time too: its constant held the bare "Some" where the variant belongs, so the field read back as "None". So
# did a constant of a variant type held by a tuple constant ("(n, 1)", open bug 81). The unit tests only build, so that
# is only seen by running it. An object taking a default ("Plain(b=b, ..p)") generates its other arguments, which must
# not be left holding the evaluated values either.
#
#   tests/codegen/check-comp-eval.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' PROGRAM <<'SPP'
cmp fun pair(x: S32) -> (S32, S32) { ret (x, x + 1) }
cmp fun both(x: S32) -> [S32; 2_uz] { ret [x, x] }
cmp fun many(x: S32) -> [S32; 2_uz] { ret [x; 2_uz] }

cmp p: (S32, S32) = pair(1)
cmp b: [S32; 2_uz] = both(1)
cmp m: [S32; 2_uz] = many(1)

cls Holder {
    !public o: Opt[S32]
    !public n: S32
}

cmp h: Holder = Holder(o=Some(val=5), n=7)

cls Plain {
    !public a: S32
    !public b: S32
}

cmp fun with_b(p: Plain, b: S32) -> Plain { ret Plain(b=b, ..p) }
cmp plain: Plain = with_b(Plain(a=1, b=2), 20)

cmp o: Opt[S32] = Some(val=8)
cmp in_tuple: (Opt[S32], S32) = (o, 1)
cmp in_repeat: [Opt[S32]; 2_uz] = [o; 2_uz]

fun show(v: S32) -> Void {
    let s = Str::from(v)
    std::console::println(&s)
    std::mem::ops::drop(s)
}

fun show_opt(v: Opt[S32]) -> Void {
    case v of {
        is Some(val) { show(val) }
        else { show(-1) }
    }
}

fun main() -> Void {
    let t = pair(5)
    show(t.0)
    show(t.1)
    let [a0, a1] = both(7)
    show(a0)
    show(a1)
    let [r0, r1] = many(9)
    show(r0)
    show(r1)
    case h.o of {
        is Some(val) { show(val) }
        else { show(-1) }
    }
    show(h.n)
    let held = in_tuple
    show_opt(held.0)
    show(held.1)
    let copies = in_repeat
    show_opt(copies.0)
    show_opt(copies.1)
    show(plain.a)
    show(plain.b)
    let q = with_b(Plain(a=5, b=6), 30)
    show(q.a)
    show(q.b)
}
SPP

read -r -d '' WANT <<'OUT'
5
6
7
7
9
9
5
7
8
1
8
8
1
20
5
30
OUT

for mode in dev rel; do
    dir="${WORK}/comp-eval-${mode}/compeval"
    new_project "${dir}"
    printf '%s\n' "${PROGRAM}" > "${dir}/src/main.spp"
    if ! build_project "comp eval [${mode}]" "${dir}" "${mode}"; then
        failures=$((failures + 1))
        continue
    fi
    run_exe "${EXE}" "${dir}/run.log"
    diff -u --label want --label got <(printf '%s\n' "${WANT}") "${dir}/run.log" > "${dir}/run.diff"
    if (( RC != 0 )) || [[ -s "${dir}/run.diff" ]]; then
        fail "comp eval [${mode}]: the run-time calls returned the wrong values (exit ${RC})" "${dir}/run.diff"
    else
        ok "comp eval [${mode}]"
    fi
done

# A pointer-sized type is as wide at compile time as on the target: "1_uz << 40_u32" fits a 64-bit "USize" and shifts
# past a 32-bit one's width (E91). Built for i686, which is refused before any code is made, so no i686 linker is
# needed; that target has neither KCFI nor BTI, which spp would otherwise refuse to build without.
dir="${WORK}/comp-eval-i686/compeval"
new_project "${dir}" $'[binary.codegen]\ncfi = false\nbti = false'
printf 'cmp a: USize = 1_uz << 40_u32\n\nfun main() -> Void {\n    let b = a\n}\n' > "${dir}/src/main.spp"
(cd "${dir}" && "${SPP}" build -m dev --target i686-unknown-linux-gnu > "${dir}/build.log" 2>&1)
if grep -q 'E91: Shift Amount Out Of Bounds Error' "${dir}/build.log"; then
    ok "comp eval [i686 USize width]"
else
    fail "comp eval [i686 USize width]: a shift past a 32-bit USize's width was not refused (E91)" "${dir}/build.log"
fi

finish

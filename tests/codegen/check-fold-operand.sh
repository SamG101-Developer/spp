#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check of a binary fold over an operand that is not a name.
# Builds a scratch project at dev and asserts:
#   - ".. + make()", "make() * .." and "id(make()).." give the fold of the tuple
#     "make" returns;
#   - "make" runs once per fold, not once per element read off its tuple;
#   - a call fold's receiver and its unfolded arguments ("make().m(xs, arg())..")
#     run once per fold, not once per element (open-bugs.md #59);
#   - what a call fold only borrows is dropped at the end of the statement, as an
#     ordinary call's temporaries are, not after the fold's calls;
#   - an "and"/"or" fold, from either side, over a tuple, a call or a pack, gives
#     the operator between each element, evaluating its operand once.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-fold-operand.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

dir="${WORK}/fold"
new_project "${dir}"
cat > "${dir}/src/main.spp" <<'EOF'
fun make() -> (S32, S32, S32) {
    std::console::println("make")
    ret (2, 3, 4)
}

fun id(a: S32) -> S32 {
    ret a
}

fun check(got: S32, want: S32, what: &StrView) -> Void {
    case got != want {
        std::console::println(what)
        std::process::exit_checked(1)
    }
}

fun main() -> Void {
    let sum = .. + make()
    let product = make() * ..
    check(sum, 9, "lhs fold")
    check(product, 24, "rhs fold")
    let ids = id(make())..
    check(ids.0 + ids.1 + ids.2, 9, "call fold")
    std::console::println("ok")
}
EOF

if build_project "fold" "${dir}" dev; then
    run_exe "${EXE}" "${dir}/run.log"
    if (( RC != 0 )) || ! grep -qx "ok" "${dir}/run.log"; then
        fail "fold: a fold over a call gave the wrong value (exit ${RC})" "${dir}/run.log"
    else
        ok "fold: a fold over a call gives the fold of its tuple"
    fi

    makes="$(grep -cx "make" "${dir}/run.log")"
    if (( makes != 3 )); then
        fail "a fold evaluated its operand once per element: \"make\" ran ${makes} times for 3 folds" "${dir}/run.log"
    else
        ok "a fold evaluates its operand once"
    fi
else
    failures=$((failures + 1))
fi

# A call fold copies its receiver and every argument it does not fold into each element's call, so a receiver or an
# argument that is a call ran once per element (open-bugs.md #59, fixed).
dir="${WORK}/fold-receiver"
new_project "${dir}"
cat > "${dir}/src/main.spp" <<'EOF'
cls C { }

sup C ext Copy { }

sup C {
    !public
    fun m(&self, x: S32, y: S32) -> Void { }
}

fun make() -> C {
    std::console::println("make")
    ret C()
}

fun arg() -> S32 {
    std::console::println("arg")
    ret 0
}

fun g(..xs: S32) -> Void {
    make().m(xs, arg())..
}

fun main() -> Void {
    g(1, 2, 3)
}
EOF

if build_project "fold-receiver" "${dir}" dev; then
    run_exe "${EXE}" "${dir}/run.log"
    makes="$(grep -cx "make" "${dir}/run.log")"
    args="$(grep -cx "arg" "${dir}/run.log")"
    if (( RC != 0 || makes != 1 || args != 1 )); then
        fail "a call fold ran its receiver ${makes} times and its unfolded argument ${args} times over 3 elements (exit ${RC})" "${dir}/run.log"
    else
        ok "a call fold evaluates its receiver and unfolded arguments once"
    fi
else
    failures=$((failures + 1))
fi

# A fold's temporaries were dropped after its calls, before the rest of the statement ran.
dir="${WORK}/fold-drops"
new_project "${dir}"
cat > "${dir}/src/main.spp" <<'EOF'
cls D {
    !public n: S32
}

sup D ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        std::console::println("drop {}", self.n)
    }
}

sup D {
    !public
    fun m(&self, x: S32) -> S32 {
        std::console::println("m {}", x)
        ret x
    }
}

fun see(d: &D, x: S32) -> S32 {
    std::console::println("see {}", x)
    ret x
}

fun say(x: S32) -> S32 {
    std::console::println("say {}", x)
    ret x
}

fun sum(t: (S32, S32), a: S32) -> S32 {
    ret t.0 + t.1 + a
}

fun main() -> Void {
    let a = sum(see(&D(n=1), (3, 4)).., say(5))
    let b = sum(D(n=2).m((6, 7)).., say(8))
    see(&D(n=3), ())..
    std::console::println("end {} {}", a, b)
}
EOF

if build_project "fold-drops" "${dir}" dev; then
    run_exe "${EXE}" "${dir}/run.log"
    got="$(tr '\n' ',' < "${dir}/run.log")"
    want="see 3,see 4,say 5,drop 1,m 6,m 7,say 8,drop 2,drop 3,end 12 21,"
    if (( RC != 0 )) || [[ "${got}" != "${want}" ]]; then
        fail "a call fold's temporaries were not dropped at the end of its statement (exit ${RC}): ${got}" "${dir}/run.log"
    else
        ok "a call fold's temporaries last to the end of its statement"
    fi
else
    failures=$((failures + 1))
fi

# "and" and "or" have no method to map to, so a fold of one stopped the compiler.
dir="${WORK}/fold-logical"
new_project "${dir}"
cat > "${dir}/src/main.spp" <<'EOF'
fun make(a: Bool, b: Bool, c: Bool) -> (Bool, Bool, Bool) {
    std::console::println("make")
    ret (a, b, c)
}

fun all(..xs: Bool) -> Bool {
    ret .. and xs
}

fun some(..xs: Bool) -> Bool {
    ret xs or ..
}

fun check(got: Bool, want: Bool, what: &StrView) -> Void {
    case got != want {
        std::console::println(what)
        std::process::exit_checked(1)
    }
}

fun main() -> Void {
    let t = (true, true, true)
    let m = (true, true, false)
    let n = (false, false, true)
    let f = (false, false, false)
    let r1 = .. and t
    check(r1, true, "and left, all true")
    let r2 = t and ..
    check(r2, true, "and right, all true")
    let r3 = .. and m
    check(r3, false, "and left, last false")
    let r4 = m and ..
    check(r4, false, "and right, last false")
    let r5 = .. or n
    check(r5, true, "or left, last true")
    let r6 = n or ..
    check(r6, true, "or right, last true")
    let r7 = .. or f
    check(r7, false, "or left, all false")
    let r8 = f or ..
    check(r8, false, "or right, all false")
    let r9 = .. and make(true, false, true)
    check(r9, false, "and over a call")
    let r10 = make(false, true, false) or ..
    check(r10, true, "or over a call")
    check(all(true, true), true, "and over a pack of two")
    check(all(true, true, true, false), false, "and over a pack of four")
    check(some(false, false), false, "or over a pack of two")
    check(some(false, false, false, true), true, "or over a pack of four")
    std::console::println("ok")
}
EOF

if build_project "fold-logical" "${dir}" dev; then
    run_exe "${EXE}" "${dir}/run.log"
    makes="$(grep -cx "make" "${dir}/run.log")"
    if (( RC != 0 )) || ! grep -qx "ok" "${dir}/run.log"; then
        fail "fold-logical: an \"and\"/\"or\" fold gave the wrong value (exit ${RC})" "${dir}/run.log"
    elif (( makes != 2 )); then
        fail "fold-logical: \"make\" ran ${makes} times for 2 folds" "${dir}/run.log"
    else
        ok "an \"and\"/\"or\" fold gives the operator between each element, its operand run once"
    fi
else
    failures=$((failures + 1))
fi

finish

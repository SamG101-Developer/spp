#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check of what a default value does at run time. Builds a scratch
# project at dev, in which every call and object initializer leaves its default
# out, and compares what it prints, in order. Asserts that a default:
#   - may open a scope (a block, "case", "loop", "is", closure, "async") or
#     make a temporary (a comparison chain), taken by more than one caller;
#   - is run by each call taking it, which drops its locals once, before the
#     callee's body, and a value written over where it is;
#   - reads its names where it is written, not in the caller, in another module
#     too, where a name relative to its own ("consts::seven") means nothing;
#   - names the callee's own generics, in a scope or a closure too;
#   - of a generic parameter, may name "Self": the type a method is called on.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-default-values.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

dir="${WORK}/defaults"
new_project "${dir}"
mkdir "${dir}/src/other"
cat > "${dir}/src/other/consts.spp" <<'EOF'
!public cmp seven: S32 = 7
!public cls P { }
sup P {
    !public cmp nine: S32 = 9
    !public fun two() -> S32 { ret 2 }
}
EOF
cat > "${dir}/src/other/user.spp" <<'EOF'
!public fun constant(a: S32 = consts::seven) -> S32 { ret a }
!public fun generic[T](x: T, a: S32 = consts::seven, b: S32 = consts::P::nine) -> S32 { ret a + b }
!public fun method(a: S32 = consts::seven + consts::P::two()) -> S32 { ret a }
!public cls Q { !public a: S32 = consts::seven }
EOF
cat > "${dir}/src/main.spp" <<'EOF'
fun show(n: S32) -> Void {
    let s = Str::from(n)
    std::console::println(&s)
}
fun flag(b: Bool) -> S32 { ret case b { 1 } else { 0 } }
fun one() -> S32 { ret 1 }
fun either() -> Str or Bool { ret false }

cls D { !public n: S32 }
sup D ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        show(self.n)
        let D(..) = self
    }
}
fun use_d(d: &D) -> S32 { ret 26 }

fun block(a: S32 = {
    let x = one()
    x + 9
}) -> Void { show(a) }
fun branch(a: S32 = one() + case one() == 1 { 10 } else { 0 }) -> Void { show(a) }
fun looped(a: S32 = loop true { exit 12 }) -> Void { show(a) }
fun pattern(a: Bool = either() is Bool(..)) -> Void { show(12 + flag(a)) }
fun chain(a: Bool = 0 < one() < 3, b: Bool = 0 < one() < 3 < 2) -> Void { show(13 + flag(a) + flag(b)) }
fun closure(a: FunRef[(S32,), S32] = |x: S32| {
    let y = x + 1
    ret y
}) -> Void { show(a(14)) }
fun future(a: Fut[S32] = async one()) -> Void { show(a.await + 15) }

fun dropped(a: S32 = {
    let d = D(n=21)
    show(20)
    22
}) -> Void { show(a) }
fun reassigned(a: S32 = {
    let mut d = D(n=27)
    d = D(n=29)
    show(28)
    30
}) -> Void { show(a) }
fun dropped_temporary(a: S32 = case true { use_d(&D(n=25)) } else { 0 }) -> Void { show(a) }

fun number[cmp n: S32](a: S32 = {
    let v = n
    v
}, b: FunRef[(), S32] = || { ret n }) -> Void { show(a + b()) }
fun typed[T](x: T, a: Vec[T] = {
    let v = Vec[T]::new()
    v
}) -> Void { show(33) }
fun typed_caller[T](x: T) -> Void { typed(1_s32) }

cls A {
    !public a: S32 = {
        let x = one()
        x + 39
    }
    !public b: Bool = 0 < one() < 3
}

cls Holds[T] { }
sup [T] Holds[T] { !public fun size(&self) -> S32 { ret 41 } }
sup P {
    !public fun of_self[T = Self](&self) -> Holds[T] { ret Holds[T]() }
    !public fun of_wrapped[T = Holds[Self]](&self) -> Holds[T] { ret Holds[T]() }
    !public fun of_static[T = Self]() -> S32 { ret 42 }
    !public fun inner(&self) -> S32 { ret self.of_self().size() + Self::of_static() }
}
cls P { }
cls Q { }
sup Q ext P { }

fun second_caller() -> Void {
    block()
    closure()
}

fun main() -> Void {
    let x = 99_s32
    let y = 98_s32
    block()
    block()
    branch()
    looped()
    pattern()
    chain()
    closure()
    closure()
    future()
    second_caller()
    dropped()
    dropped()
    dropped_temporary()
    reassigned()
    reassigned()
    number[15]()
    number[16]()
    typed(1_s32)
    typed(true)
    typed_caller(true)
    let p = A()
    let q = A()
    show(p.a + flag(p.b))
    show(q.a + flag(q.b))
    loop i in std::range::Range[S32]::between(0_s32, 2_s32) { block() }
    show(x)
    show(y)
    show(other::user::constant())
    show(other::user::generic(true))
    show(other::user::method())
    let r = other::user::Q()
    show(r.a)
    let own: Holds[P] = P().of_self()
    let wrapped: Holds[Holds[P]] = P().of_wrapped()
    let inherited: Holds[Holds[Q]] = Q().of_wrapped()
    show(own.size() + wrapped.size() + inherited.size())
    show(P::of_static())
    show(P().inner())
}
EOF

want="10 10 11 12 13 14 15 15 16 10 15 20 21 22 20 21 22 25 26 27 28 29 30 27 28 29 30 30 32 33 33 33 41 41 10 10 99 98 7 16 9 7 123 42 83"
if build_project "defaults" "${dir}" dev; then
    run_exe "${EXE}" "${dir}/run.log"
    got="$(tr -d '\r' < "${dir}/run.log" | xargs)"
    if (( RC == 0 )) && [[ "${got}" == "${want}" ]]; then
        ok "defaults: every one was run where it was taken"
    else
        fail "defaults: printed \"${got}\", not \"${want}\" (exit ${RC})" "${dir}/run.log"
    fi
else
    failures=$((failures + 1))
fi

finish

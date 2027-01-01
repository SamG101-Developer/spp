#!/usr/bin/env bash
# platforms: linux macos windows

# A class extending a "Fun*" type is called as a function is, by its own "call_ref", "call_mut" or "call_mov", and is
# otherwise a class like any other. It used to be taken for a closure: "f(x)" jumped through a code pointer nothing set,
# and dropping one freed an environment nothing set, without dropping its fields. Asserts, at dev and rel:
#   - "f(x)" runs the class's method, of each kind, for any number of arguments, on a variable, a temporary, a borrow,
#     an attribute and an element, and through a generic's constraint, of its own kind or a wider one;
#   - its parameters are ordinary ones, borrows included;
#   - what it owns is dropped once, called or not, and one field can be moved out of it;
#   - it is no bigger than its fields.
#
#   [JOBS=4] [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-functors.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' PRELUDE <<'EOF'
use std::console::println

cls Noisy { !public n: S32 }
sup Noisy ext std::ops::drop::Drop { fun drop(self) -> Void { println("drop {}", self.n) } }

cls Adds { !public k: S32 }
sup Adds ext FunRef[(S32,), S32] {
    fun call_ref(&self, x: S32) -> S32 { ret x + self.k }
}

cls Counts { !public k: S32 }
sup Counts ext FunMut[(S32,), S32] {
    fun call_mut(&mut self, x: S32) -> S32 {
        self.k += x
        ret self.k
    }
}

cls Gives { !public held: Noisy }
sup Gives ext FunMov[(S32,), S32] {
    fun call_mov(self, x: S32) -> S32 { ret x + self.held.n }
}

cls Reads { !public held: Noisy
    !public k: S32 }
sup Reads ext FunRef[(S32,), S32] {
    fun call_ref(&self, x: S32) -> S32 { ret x + self.held.n }
}

cls Nothing { }
sup Nothing ext FunRef[(), S32] { fun call_ref(&self) -> S32 { ret 7_s32 } }

cls Three { !public k: S32 }
sup Three ext FunRef[(S32, U64, Bool), Void] {
    fun call_ref(&self, a: S32, b: U64, c: Bool) -> Void { println("three {} {} {} {}", self.k, a, b, c) }
}

cls Wraps[T] { !public k: T }
sup [T: Copy] Wraps[T] ext FunRef[(S32,), T] { fun call_ref(&self, x: S32) -> T { ret self.k } }

cls Sums { }
sup Sums ext FunRef[(&Noisy, &mut S32), Void] {
    fun call_ref(&self, from: &Noisy, into: &mut S32) -> Void { into += from.n }
}

cls Finds { }
sup Finds ext FunRef[(S32,), Some[S32]] { fun call_ref(&self, x: S32) -> Some[S32] { ret Some(val=x) } }

cls Shows { }
sup Shows ext FunMov[(Str, Noisy), USize] {
    fun call_mov(self, name: Str, given: Noisy) -> USize {
        println("{} {}", name, given.n)
        ret 4_uz
    }
}
EOF

declare -A BODY WANT

BODY[calls]='
cls Holder { !public f: Adds }
fun through_ref(f: &Adds) -> S32 { ret f(5_s32) }
fun through_mut(f: &mut Counts) -> S32 { ret f(5_s32) }
fun main() -> Void {
    let a = Adds(k=10_s32)
    println("ref {} {}", a(5_s32), a(6_s32))
    let mut c = Counts(k=10_s32)
    println("mut {}", c(5_s32))
    println("mut {}", c(5_s32))
    println("state {}", c.k)
    let n = Nothing()
    println("none {}", n())
    let t = Three(k=1_s32)
    t(2_s32, 3_u64, true)
    println("temporary {}", Adds(k=20_s32)(5_s32))
    println("borrowed {} {}", through_ref(&a), through_mut(&mut c))
    let h = Holder(f=Adds(k=30_s32))
    println("attribute {}", h.f(5_s32))
    let mut fs = Vec[Adds]::new()
    fs.append(Adds(k=40_s32))
    println("element {}", (fs[0_uz])(5_s32))
    let w = Wraps[U64](k=50_u64)
    println("generic class {}", w(1_s32))
    let closure = |x: S32 caps &a| -> S32 { ret a(x) }
    println("captured {}", closure(5_s32))
}'
WANT[calls]='ref 15 16
mut 15
mut 20
state 20
none 7
three 1 2 3 true
temporary 25
borrowed 15 25
attribute 35
element 45
generic class 50
captured 15'

BODY[generics]='
fun by_ref[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
fun by_borrow[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
fun by_mut[F: FunMut[(S32,), S32]](mut f: F) -> S32 {
    let x = f(1_s32)
    ret x + f(2_s32)
}
fun by_mov[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }
fun widened[F: FunMov[(S32,), Opt[S32]]](f: F, clear: Bool) -> Opt[S32] {
    let mut r = f(1_s32)
    case clear { r = None }
    ret r
}
fun make() -> Adds { ret Adds(k=10_s32) }
fun main() -> Void {
    println("ref {}", by_ref(make()))
    let a = make()
    println("borrow {}", by_borrow(&a))
    println("mut {}", by_mut(Counts(k=10_s32)))
    println("mov {}", by_mov(Gives(held=Noisy(n=10_s32))))
    println("ref as mut {}", by_mut(make()))
    println("ref as mov {}", by_mov(make()))
    println("mut as mov {}", by_mov(Counts(k=10_s32)))
    println("closure {}", by_mov(|x: S32| -> S32 { ret x }))
    println("widened {} {}", widened(Finds(), false).is_some(), widened(Finds(), true).is_some())
    let v = Vec::from(&[1_s32, 2_s32])
    loop x in v.iter_mov().map(make()) { println("map {}", x) }
}'
WANT[generics]='ref 23
borrow 23
mut 24
drop 10
mov 11
ref as mut 23
ref as mov 11
mut as mov 11
closure 1
widened true false
map 11
map 12'

BODY[arguments]='
fun sums[F: FunMov[(&Noisy, &mut S32), Void]](f: F, from: &Noisy, into: &mut S32) -> Void { f(from, into) }
fun main() -> Void {
    let v = Noisy(n=2_s32)
    let mut total = 10_s32
    let s = Sums()
    s(&v, &mut total)
    println("borrows {}", total)
    let shows = Shows()
    println("moved {}", shows(Str::from("four"), Noisy(n=1_s32)))
    s.call_ref(&v, &mut total)
    println("named {}", total)
    sums(s, &v, &mut total)
    println("borrows, generic {}", total)
}'
WANT[arguments]='borrows 12
four 1
drop 1
moved 4
named 14
borrows, generic 16
drop 2'

BODY[drops]='
fun gives(n: S32) -> Gives { ret Gives(held=Noisy(n=n)) }
fun generic[F: FunMov[(S32,), S32]](f: F) -> Void { println("not called") }
fun main() -> Void {
    case true { let f = gives(1_s32) }
    println("left")
    case true {
        let f = gives(2_s32)
        println("called {}", f(1_s32))
    }
    case true {
        let r = Reads(held=Noisy(n=3_s32), k=4_s32)
        println("called {} {}", r(1_s32), r(2_s32))
    }
    generic(gives(4_s32))
    std::mem::ops::drop(gives(5_s32))
    println("dropped")
    case true {
        let r = Reads(held=Noisy(n=6_s32), k=4_s32)
        let taken = r.held
        println("taken {} {}", taken.n, r.k)
    }
    let mut v = Vec[Gives]::new()
    v.append(gives(7_s32))
    v.append(gives(8_s32))
}'
WANT[drops]='drop 1
left
drop 2
called 3
called 4 5
drop 3
not called
drop 4
drop 5
dropped
taken 6 4
drop 6
drop 7
drop 8'

BODY[sizes]='
use std::mem::ops::size_of
fun main() -> Void {
    println("{} {} {}", size_of[Nothing](), size_of[Adds](), size_of[Reads]())
}'
WANT[sizes]='0 4 8'

# Build and run one group at one mode, leaving its output under "${WORK}".
run_group() {
    local group="$1" mode="$2" dir="${WORK}/$1-$2"
    new_project "${dir}"
    printf '%s\n%s\n' "${PRELUDE}" "${BODY[${group}]}" > "${dir}/src/main.spp"
    build_project "${group} [${mode}]" "${dir}" "${mode}" > "${dir}/failed.log" || return
    rm "${dir}/failed.log"
    run_exe "${EXE}" "${dir}/run.log" > /dev/null 2>&1
    echo "${RC}" > "${dir}/status"
}

# Cloned once, before the builds that share it start side by side.
std_vcs > /dev/null

GROUPS_RUN=(calls generics arguments drops sizes)
jobs=0
for group in "${GROUPS_RUN[@]}"; do
    for mode in dev rel; do
        run_group "${group}" "${mode}" &
        jobs=$((jobs + 1))
        if (( jobs >= ${JOBS:-4} )); then
            wait
            jobs=0
        fi
    done
done
wait

for group in "${GROUPS_RUN[@]}"; do
    for mode in dev rel; do
        dir="${WORK}/${group}-${mode}"
        if [[ ! -f "${dir}/status" ]]; then
            fail "functors, ${group} [${mode}]: not built" "${dir}/failed.log"
            continue
        fi
        diff -u --label want --label got <(printf '%s\n' "${WANT[${group}]}") "${dir}/run.log" > "${dir}/run.diff"
        if [[ "$(cat "${dir}/status")" != 0 || -s "${dir}/run.diff" ]]; then
            fail "functors, ${group} [${mode}]: (exit $(cat "${dir}/status"))" "${dir}/run.diff"
        else
            ok "functors, ${group} [${mode}]"
        fi
    done
done

finish

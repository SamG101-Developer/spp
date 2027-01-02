#!/usr/bin/env bash
# platforms: linux macos windows

# End-to-end check that dropping a value runs every destructor it owns. A closure dropped without being called drops
# what it captured by value, newest first, through the destructor its environment's header points to; one that is called
# leaves that to its body; a borrowed or copied capture is not dropped. A generator destroyed at a "gen" drops what its
# frame still owns there, innermost scope and newest first; what it yielded,
# consumed, or has not declared yet is not dropped, one partly moved loses only what is left of it, and one that
# finished drops nothing more, a local hidden by an "is" binding of the statement it is suspended in included. One
# dropped before it was ever resumed drops its by-value parameters, newest first: its body has not run, so they are all
# it owns, an instantiation of a generic coroutine included. What either drops goes through the value's own destructor,
# even one nothing written calls (a "Vec" drops its elements, not only its buffer). An array moved out element by
# element ("iter_mov", "reverse_iter_mov") yields each in order, and dropped part-way drops only the elements it has not
# yielded. A type extending two bases that each declare an attribute of one name holds and drops both, each filled from
# its own base's default. A second program covers where the compiler drops what nothing moved on (affine ownership):
# scope ends, early returns, overwrites of a local and of a field, a borrowed temporary, the rest of a temporary a part
# was read off, a part a destructure skipped, a discarded temporary, an "is" binding, the paths of a join (a "case" and
# a loop's exit and condition), a loop condition's temporary per evaluation, a "case" over a temporary it keeps, and
# "self" left whole at the end of its own "drop". What an unfinished value holds is dropped by an exit, newest
# first (check-ownership checks that it is dropped once). The unit tests only build these, so a destructor that never
# runs is only seen by running it.
#
#   [SPPC_LIB=path/to/libsppc.so] tests/codegen/check-drops.sh [path/to/spp]

# shellcheck source=tests/codegen/lib.sh
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh" "$@"

read -r -d '' PROGRAM <<'SPP'
cls Noisy {
    !public n: U64
}

sup Noisy ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        let s = Str::from(self.n)
        std::console::print("dropped ")
        std::console::println(&s)
        std::mem::ops::drop(s)
        let Noisy(..) = self
    }
}

cls Trio {
    !public a: Noisy
    !public b: Noisy
    !public c: Noisy
}

cls Outer {
    !public t: Trio
    !public d: Noisy
}

fun consume(x: Noisy) -> U64 {
    let n = x.n
    std::mem::ops::drop(x)
    ret n
}

cor param(x: Noisy) -> Gen[U64] {
    gen 1_u64
    std::mem::ops::drop(x)
}

cls Wrap[T] {
    !public a: T
}

sup [T] Wrap[T] {
    !public
    cor take(self) -> Gen[U64] {
        gen 1_u64
        std::mem::ops::drop(self)
    }
}

cor two_params(x: Noisy, y: Noisy) -> Gen[U64] {
    gen 1_u64
    std::mem::ops::drop(x)
    std::mem::ops::drop(y)
}

cor locals() -> Gen[U64] {
    let a = Noisy(n=10_u64)
    let b = Noisy(n=11_u64)
    gen 1_u64
    let c = Noisy(n=12_u64)
    std::mem::ops::drop(a)
    std::mem::ops::drop(b)
    std::mem::ops::drop(c)
}

cor yields() -> Gen[Noisy] {
    let a = Noisy(n=20_u64)
    gen a
}

cor consumed_before() -> Gen[U64] {
    let a = Noisy(n=30_u64)
    std::mem::ops::drop(a)
    gen 1_u64
}

cor nested() -> Gen[U64] {
    let outer = Noisy(n=50_u64)
    {
        let inner = Noisy(n=51_u64)
        gen 1_u64
        std::mem::ops::drop(inner)
    }
    std::mem::ops::drop(outer)
}

cor in_loop() -> Gen[U64] {
    let mut i = 0_u64
    loop i < 3_u64 {
        let v = Noisy(n=60_u64 + i)
        gen i
        std::mem::ops::drop(v)
        i += 1_u64
    }
}

cor generic[T](x: T) -> Gen[U64] {
    gen 1_u64
    std::mem::ops::drop(x)
}

cor partial() -> Gen[U64] {
    let t = Trio(a=Noisy(n=100_u64), b=Noisy(n=101_u64), c=Noisy(n=102_u64))
    std::mem::ops::drop(t.b)
    gen 1_u64
    std::mem::ops::drop(t.a)
    std::mem::ops::drop(t.c)
}

cor partial_nested() -> Gen[U64] {
    let o = Outer(t=Trio(a=Noisy(n=110_u64), b=Noisy(n=111_u64), c=Noisy(n=112_u64)), d=Noisy(n=113_u64))
    std::mem::ops::drop(o.t.a)
    gen 1_u64
    std::mem::ops::drop(o.t.b)
    std::mem::ops::drop(o.t.c)
    std::mem::ops::drop(o.d)
}

cor shadowed(o: &Opt[Noisy]) -> Gen[U64] {
    let x = Noisy(n=230_u64)
    let b = o is Some[Noisy](&val as x) and {
        gen 1_u64
        true
    }
    std::mem::ops::drop(x)
}

cls BaseB {
    !public a: Noisy = Noisy(n=120_u64)
}

cls BaseC {
    !public a: Noisy = Noisy(n=121_u64)
}

cls Both { }
sup Both ext BaseB { }
sup Both ext BaseC { }

# A closure capturing by mutable borrow is dropped at its scope's end like any other value (it was once exempt): what
# it also captured by value is dropped with it.
fun mut_capture_scope_end() -> Void {
    let mut m = 0_u64
    let f = Noisy(n=12_u64)
    let c7 = |y: U64 caps &mut m, f| y
}

# A closure capturing only by mutable borrow keeps its environment on the stack, as one capturing by "&" does: given
# out of line to a "FunMov" parameter, it is called there, and its environment is not freed (only an owned one is).
!std::llvm::no_inline
fun run_mov[F: FunMov[(), Void]](f: F) -> Void { f() }

fun main() -> Void {
    std::console::println("closure dropped uncalled")
    let a = Noisy(n=1_u64)
    let c1 = |y: U64 caps a| y
    std::mem::ops::drop(c1)

    std::console::println("two captures, dropped uncalled")
    let b1 = Noisy(n=2_u64)
    let b2 = Noisy(n=3_u64)
    let c2 = |y: U64 caps b1, b2| y
    std::mem::ops::drop(c2)

    std::console::println("closure called, its body consumes")
    let d = Noisy(n=4_u64)
    let c3 = |caps d| -> U64 { consume(d) }
    let r = c3()

    std::console::println("borrowed capture")
    let e = Noisy(n=5_u64)
    let c4 = |caps &e| -> U64 { 7_u64 }
    std::mem::ops::drop(c4)
    std::mem::ops::drop(e)

    std::console::println("mutable-borrow capture, dropped at its scope's end")
    mut_capture_scope_end()

    std::console::println("mutable-borrow capture, consumed out of line")
    let mut count = 0_u64
    run_mov(|caps &mut count| { count@ = count + 13_u64 })
    std::console::println("{}", count)

    std::console::println("copied capture")
    let k = 9_u64
    let c5 = |y: U64 caps k| y + k
    std::mem::ops::drop(c5)

    std::console::println("captured vector, dropped uncalled")
    let mut tv = Vec[Trio]::new()
    tv.append(Trio(a=Noisy(n=6_u64), b=Noisy(n=7_u64), c=Noisy(n=8_u64)))
    let c6 = |y: U64 caps tv| y
    std::mem::ops::drop(c6)

    std::console::println("generator: parameter")
    let mut g1 = param(Noisy(n=1_u64))
    let r1 = g1.res()
    std::mem::ops::drop(g1)

    std::console::println("generator: locals declared before")
    let mut g2 = locals()
    let r2 = g2.res()
    std::mem::ops::drop(g2)

    std::console::println("generator: yielded value")
    let mut g3 = yields()
    let r3 = g3.res()
    case r3 of {
        is Noisy(..) { std::mem::ops::drop(r3) }
        else { }
    }
    std::mem::ops::drop(g3)

    std::console::println("generator: consumed before")
    let mut g4 = consumed_before()
    let r4 = g4.res()
    std::mem::ops::drop(g4)

    std::console::println("generator: nested scopes")
    let mut g6 = nested()
    let r6 = g6.res()
    std::mem::ops::drop(g6)

    std::console::println("generator: loop, destroyed on the second iteration")
    let mut g7 = in_loop()
    let r7a = g7.res()
    let r7b = g7.res()
    std::mem::ops::drop(g7)

    std::console::println("generator: generic")
    let mut g8 = generic(Noisy(n=80_u64))
    let r8 = g8.res()
    std::mem::ops::drop(g8)

    std::console::println("generator: finished")
    let mut g9 = param(Noisy(n=90_u64))
    let r9a = g9.res()
    let r9b = g9.res()
    std::mem::ops::drop(g9)

    std::console::println("generator: partly moved")
    let mut g10 = partial()
    let r10 = g10.res()
    std::mem::ops::drop(g10)

    std::console::println("generator: partly moved, nested")
    let mut g11 = partial_nested()
    let r11 = g11.res()
    std::mem::ops::drop(g11)

    std::console::println("generator: never resumed")
    let g12 = param(Noisy(n=130_u64))
    std::mem::ops::drop(g12)

    std::console::println("generator: never resumed, two parameters")
    let g13 = two_params(Noisy(n=140_u64), Noisy(n=141_u64))
    std::mem::ops::drop(g13)

    std::console::println("generator: never resumed, generic")
    let g14 = generic(Noisy(n=150_u64))
    std::mem::ops::drop(g14)

    std::console::println("generator: never resumed, generic method")
    let g15 = Wrap[Noisy](a=Noisy(n=160_u64)).take()
    std::mem::ops::drop(g15)

    std::console::println("generator: never resumed, the second of a concat")
    let mut v1 = Vec[Noisy]::new()
    v1.append(Noisy(n=170_u64))
    v1.append(Noisy(n=171_u64))
    let mut v2 = Vec[Noisy]::new()
    v2.append(Noisy(n=172_u64))
    let mut g16 = v1.iter_mov().concat(v2.iter_mov())
    let r16 = g16.res()
    std::mem::ops::drop(r16)
    std::mem::ops::drop(g16)

    std::console::println("array: moved out in full")
    let a1 = [Noisy(n=180_u64), Noisy(n=181_u64)]
    loop x in a1.iter_mov() { std::mem::ops::drop(x) }

    std::console::println("array: moved out in reverse")
    let a2 = [Noisy(n=190_u64), Noisy(n=191_u64)]
    loop x in a2.reverse_iter_mov() { std::mem::ops::drop(x) }

    std::console::println("array: left after one")
    let a3 = [Noisy(n=200_u64), Noisy(n=201_u64), Noisy(n=202_u64)]
    loop x in a3.iter_mov() {
        std::mem::ops::drop(x)
        exit
    }

    std::console::println("array: left after one, reversed")
    let a4 = [Noisy(n=210_u64), Noisy(n=211_u64), Noisy(n=212_u64)]
    loop x in a4.reverse_iter_mov() {
        std::mem::ops::drop(x)
        exit
    }

    std::console::println("array: never resumed")
    let g17 = [Noisy(n=220_u64), Noisy(n=221_u64)].iter_mov()
    std::mem::ops::drop(g17)

    std::console::println("generator: a local hidden by an is binding of the suspended statement")
    let o23: Opt[Noisy] = Some(val=Noisy(n=231_u64))
    let mut g23 = shadowed(&o23)
    let r23 = g23.res()
    std::mem::ops::drop(g23)
    std::mem::ops::drop(o23)

    std::console::println("two bases sharing an attribute name")
    let both = Both()
    std::mem::ops::drop(both)
    std::console::println("end")
}
SPP

read -r -d '' WANT <<'OUT'
closure dropped uncalled
dropped 1
two captures, dropped uncalled
dropped 3
dropped 2
closure called, its body consumes
dropped 4
borrowed capture
dropped 5
mutable-borrow capture, dropped at its scope's end
dropped 12
mutable-borrow capture, consumed out of line
13
copied capture
captured vector, dropped uncalled
dropped 8
dropped 7
dropped 6
generator: parameter
dropped 1
generator: locals declared before
dropped 11
dropped 10
generator: yielded value
dropped 20
generator: consumed before
dropped 30
generator: nested scopes
dropped 51
dropped 50
generator: loop, destroyed on the second iteration
dropped 60
dropped 61
generator: generic
dropped 80
generator: finished
dropped 90
generator: partly moved
dropped 101
dropped 102
dropped 100
generator: partly moved, nested
dropped 110
dropped 113
dropped 112
dropped 111
generator: never resumed
dropped 130
generator: never resumed, two parameters
dropped 141
dropped 140
generator: never resumed, generic
dropped 150
generator: never resumed, generic method
dropped 160
generator: never resumed, the second of a concat
dropped 170
dropped 171
dropped 172
array: moved out in full
dropped 180
dropped 181
array: moved out in reverse
dropped 191
dropped 190
array: left after one
dropped 200
dropped 202
dropped 201
array: left after one, reversed
dropped 212
dropped 211
dropped 210
array: never resumed
dropped 221
dropped 220
generator: a local hidden by an is binding of the suspended statement
dropped 230
dropped 231
two bases sharing an attribute name
dropped 121
dropped 120
end
OUT

# Where the compiler drops what nothing moved on (affine ownership): each case is a function, so what it owns is
# dropped before the next label prints.
read -r -d '' AFFINE <<'SPP'
cls Noisy {
    !public n: U64
}

sup Noisy ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        let s = Str::from(self.n)
        std::console::print("dropped ")
        std::console::println(&s)
        let Noisy(..) = self
    }
}

cls Pair2 {
    !public a: Noisy
    !public b: Noisy
}

cls DropPair {
    !public a: Noisy
    !public b: Noisy
}

sup DropPair ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        std::console::println("DropPair.drop")
        let DropPair(..) = self
    }
}

sup Noisy ext std::ops::eq::Eq[Noisy] {
    fun eq(&self, that: &Noisy) -> Bool { ret self.n == that.n }
}

cls DropsOwn {
    !public inner: Noisy
}

sup DropsOwn ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        std::console::println("own drop")
    }
}

fun mk(n: U64) -> Noisy { ret Noisy(n=n) }
fun peek(x: &Noisy) -> Void { }
fun take(x: Noisy) -> Void { }
fun small(x: &Noisy) -> Bool { ret x.n < 502_u64 }

fun scope_end() -> Void {
    let x = Noisy(n=300_u64)
}

fun early(flag: Bool) -> Void {
    let a = Noisy(n=301_u64)
    case flag { ret }
    let b = Noisy(n=302_u64)
}

fun overwrite() -> Void {
    let mut o = Noisy(n=310_u64)
    o = Noisy(n=311_u64)
    std::console::println("after write")
}

fun field_overwrite() -> Void {
    let mut p = Pair2(a=Noisy(n=320_u64), b=Noisy(n=321_u64))
    p.a = Noisy(n=322_u64)
    std::console::println("written")
}

fun borrowed_temporary() -> Void {
    peek(&mk(330_u64))
    std::console::println("after statement")
}

fun part_of_temporary() -> Void {
    let a = Pair2(a=Noisy(n=340_u64), b=Noisy(n=341_u64)).a
    std::console::println("after statement")
}

cls Based {
    !public own: Noisy
}
sup Based ext Pair2 { }

fun skipped_inherited() -> Void {
    let d = Based(own=Noisy(n=352_u64), a=Noisy(n=353_u64), b=Noisy(n=354_u64))
    let Based(own, a, ..) = d
    std::console::println("after destructure")
}

fun skipped_part() -> Void {
    let p = Pair2(a=Noisy(n=350_u64), b=Noisy(n=351_u64))
    let Pair2(a, ..) = p
    std::console::println("after destructure")
}

fun discarded() -> Void {
    mk(360_u64)
    std::console::println("after")
}

fun is_binding() -> Void {
    let o: Opt[Noisy] = Some(val=Noisy(n=370_u64))
    case o is Some(val as v) { std::console::println("matched") }
    std::console::println("after")
}

fun join(flag: Bool, n: U64) -> Void {
    let x = Noisy(n=n)
    case flag { take(x) }
    std::console::println("after case")
}

fun eats(x: Noisy) -> Bool { ret false }
fun holds(x: &Noisy) -> Bool { ret true }

cls InnerN {
    !public b: Noisy
    !public c: Noisy
}

cls OuterN {
    !public a: InnerN
}

fun mk_outer() -> OuterN { ret OuterN(a=InnerN(b=Noisy(n=460_u64), c=Noisy(n=461_u64))) }

fun swap() -> Void {
    let mut a = Noisy(n=440_u64)
    let mut b = Noisy(n=441_u64)
    a, b = b, a
    std::console::println("swapped")
}

fun discarded_block() -> Void {
    let s = Noisy(n=450_u64)
    { s }
    std::console::println("after block")
}

fun field_chain() -> Void {
    let b = mk_outer().a.b
    std::console::println("after chain")
}

fun short_circuit(flag: Bool, n: U64) -> Void {
    let ok = flag and holds(&Noisy(n=n))
    std::console::println("after and")
}

fun nothing() -> Void { }

fun guard_temporary(o: Opt[U64]) -> Void {
    case o of {
        is Some(val) and holds(&Noisy(n=val)) { std::console::println("matched") }
        else { std::console::println("else") }
    }
}

fun closure_temporary() -> Void {
    let f = |x: U64| holds(&Noisy(n=x))
    let b = f(520_u64)
    std::console::println("after call")
}

fun call_mov[F: FunMov[(), Void]](f: F) -> Void {
    f()
    std::console::println("after call")
}

fun closure_captures() -> Void {
    let x = Noisy(n=530_u64)
    call_mov(|caps x| -> Void { std::console::println("in closure") })
    let y = Noisy(n=531_u64)
    let g = |caps y| -> Void { std::console::println("in local closure") }
    g()
    std::console::println("after local call")
}

fun closure_returns_capture() -> Void {
    let x = Noisy(n=532_u64)
    let f = |caps x| x
    let h = f()
    std::console::println("returned capture")
    let p = || (|v: Noisy| v)(Noisy(n=533_u64))
    let q = p()
    std::console::println("returned parameter")
}

fun case_skip_on_drop_type() -> Void {
    let p = DropPair(a=Noisy(n=537_u64), b=Noisy(n=538_u64))
    case p of {
        is DropPair(a, ..) { std::console::println("bound a") }
    }
    std::console::println("after case")
}

fun case_compare_borrows(n: U64) -> Void {
    let s = Noisy(n=539_u64)
    let y = Noisy(n=n)
    case s of {
        == y { std::console::println("equal") }
        else { std::console::println("unequal") }
    }
    let kept = y
    std::console::println("after compare")
}

# A value held at a "skip" but on no other way back to the loop's head is dropped at the "skip" (bug-hunt 35: the
# head join's drops for a "skip" edge were thrown away, so 543 leaked).
fun skip_holding_a_value() -> Void {
    let mut x: Noisy
    let mut i = 0_u64
    loop i < 3_u64 {
        i = i + 1_u64
        x = Noisy(n=541_u64 + i)
        case i == 2_u64 { skip }
        take(x)
    }
    std::console::println("after skip loop")
}

# Likewise for an "exit skip" continuing the outer loop from an inner one.
fun exit_skip_holding_a_value() -> Void {
    let mut x: Noisy
    let mut i = 0_u64
    loop i < 2_u64 {
        i = i + 1_u64
        x = Noisy(n=545_u64 + i)
        loop true {
            case i == 1_u64 { exit skip }
            exit
        }
        take(x)
    }
    std::console::println("after exit skip loop")
}

fun narrowed_field_overwrite() -> Void {
    let mut o: Opt[Pair2] = Some[Pair2](val=Pair2(a=Noisy(n=534_u64), b=Noisy(n=536_u64)))
    case o of {
        is Some[Pair2](..) { o.val.a = Noisy(n=535_u64) }
        else { }
    }
    std::console::println("overwritten")
}

fun void_tuple() -> Void {
    let t = (nothing(), Noisy(n=540_u64))
    std::console::println("built")
}

fun loop_trailing_place() -> Void {
    let mut i = 0_u64
    loop i < 2_u64 {
        let s = Noisy(n=550_u64 + i)
        i += 1_u64
        s
    }
    std::console::println("after loop")
}

cls Guarded {
    !public a: Noisy
    !public b: Noisy
}

sup Guarded ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        std::console::println("Guarded.drop")
    }
}

sup Guarded {
    !public
    fun close(self) -> Void {
        let Self(..) = self
        std::console::println("closed")
    }
}

fun mk_guarded(n: U64) -> Guarded { ret Guarded(a=Noisy(n=n), b=Noisy(n=n + 1_u64)) }

fun taken_apart() -> Void {
    mk_guarded(600_u64).close()
    let y = mk_guarded(610_u64)
    let Guarded(a, ..) = y
    let Guarded(..) = mk_guarded(620_u64)
    let mut z = mk_guarded(630_u64)
    let Guarded(..) = z
    z = mk_guarded(640_u64)
    std::console::println("end of scope")
}

fun taken_apart_on_one_path(flag: Bool) -> Void {
    let w = mk_guarded(650_u64)
    case flag { let Guarded(..) = w }
    std::console::println("after case")
}

fun vec_of_boxes() -> Void {
    let mut v = Vec[std::single::Single[Noisy]]::new()
    v.append(std::single::Single::new(Noisy(n=660_u64)))
    v.append(std::single::Single::new(Noisy(n=661_u64)))
    std::console::println("filled")
}

fun is_bare(o: Opt[Noisy]) -> Void {
    let b = o is Some(val as y)
    std::console::println("after is")
}

fun is_moves_binding(o: Opt[Noisy]) -> Void {
    let b = o is Some(val as y) and takes(y)
    std::console::println("after is")
}

fun takes(x: Noisy) -> Bool { ret true }

fun mk_opt(n: U64) -> Opt[Noisy] { ret Some(val=Noisy(n=n)) }

fun is_temporary_subject() -> Void {
    let b = mk_opt(720_u64) is Some(val as y) and y.n > 0_u64
    std::console::println("after is")
    let c = mk_opt(721_u64) is Some(val as z) and takes(z)
    std::console::println("after moving is")
}

fun is_on_the_right(flag: Bool) -> Void {
    let b = flag and mk_opt(740_u64) is Some(val as y)
    std::console::println("after and")
    let c = flag or mk_opt(741_u64) is Some(val as z)
    std::console::println("after or")
}

fun is_on_the_right_read_further_on(flag: Bool) -> Void {
    let b = flag and mk_opt(760_u64) is Some(val as y) and y.n > 0_u64
    std::console::println("after the chain")
}

fun guard_temporary(k: U64) -> Void {
    case Some(val=k) of {
        is Some(val as n) and mk_opt(n) is Some(val as y) and y.n > 770_u64 {
            std::console::println("guard true")
        }
        else {
            std::console::println("guard false")
        }
    }
}

fun is_on_the_right_read_in_the_body(stop_at: U64) -> Void {
    let mut i = 0_u64
    loop i < 3_u64 and mk_opt(780_u64 + i) is Some(val as y) and y.n != stop_at {
        i = i + 1_u64
        std::console::println("body")
    }
    std::console::println("after loop")
}

fun is_on_the_right_read_in_a_case_branch(flag: Bool, n: U64) -> Void {
    case flag and mk_opt(n) is Some(val as y) and y.n > 790_u64 {
        std::console::println("case true")
    }
    else {
        std::console::println("case false")
    }
}

# What the loop is entered holding and the body moves is dropped on the way in: every iteration (and none) starts
# from the head, where the entry and the body's end meet.
fun reassigned_then_moved_in_a_loop(n: U64) -> Void {
    let mut x = Noisy(n=810_u64)
    let mut i = 0_u64
    loop i < n {
        x = Noisy(n=811_u64 + i)
        let t = takes(x)
        i = i + 1_u64
    }
    std::console::println("after loop")
}

# An "exit exit" in an inner loop whose body is checked more than once is the outer loop's way out once.
fun exit_two_loops(a: Bool, b: Bool, k: Bool) -> Void {
    let s = Noisy(n=820_u64)
    loop a {
        loop b {
            case k { exit exit }
        }
        let t = takes(s)
        exit
    }
    std::console::println("after loops")
}

# "(x)" is "x": moved once.
fun parenthesised_place() -> Void {
    let x = Noisy(n=830_u64)
    let y = (x)
    let z = Noisy(n=831_u64)
    let t = takes((z))
    std::console::println("after parens")
}

# Paths that disagree about one field drop only that field where they meet: what they agree on is held after.
cls Three {
    !public x: Noisy
    !public y: Noisy
    !public z: Noisy
}

fun one_field_disagreed(flag: Bool) -> Void {
    let p = Three(x=Noisy(n=840_u64), y=Noisy(n=841_u64), z=Noisy(n=842_u64))
    case flag { let t = takes(p.x) }
    else { }
    let y = p.y
    std::console::println("after the join")
}

# A field read through forwarding off a temporary: the temporary is dropped as its statement ends.
cls Forwarded { !public v: U64 }
cls Forwarder { !public inner: Forwarded }

sup Forwarder ext std::ops::fwd::FwdRef[Forwarded] {
    cor fwd_ref(&self) -> std::generator::GenOnce[&Forwarded] { gen &self.inner }
}

sup Forwarder ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        std::console::println("Forwarder.drop")
        let Forwarder(..) = self
    }
}

fun forwarded_off_a_temporary() -> Void {
    let v = Forwarder(inner=Forwarded(v=1_u64)).v
    std::console::println("after the statement")
}

# Overwriting one field while another was moved on one path only drops the field written over.
fun overwrite_beside_a_maybe_moved_field(flag: Bool) -> Void {
    let mut p = Three(x=Noisy(n=850_u64), y=Noisy(n=851_u64), z=Noisy(n=852_u64))
    case flag { let t = takes(p.y) }
    else { }
    p.x = Noisy(n=853_u64)
    std::console::println("after the write")
}

# A temporary "case" subject a variant pattern only tests is dropped once, by the branch keeping it.
fun case_over_a_temporary_variant() -> Void {
    case mk_opt(860_u64) of {
        is Some(..) { std::console::println("matched") }
        else { }
    }
    std::console::println("after the case")
}

fun guard_fails(ok: Bool) -> Res[Bool, Bool] {
    case ok { ret Pass(val=true) }
    ret Fail(err=false)
}

# A guard leaving through "?" drops the temporary subject its branch keeps.
fun guard_leaves_early(ok: Bool) -> Res[Bool, Bool] {
    case mk_opt(870_u64) of {
        is Some(..) and guard_fails(ok)? { std::console::println("guard held") }
        else { }
    }
    ret Pass(val=true)
}

fun is_on_the_right_in_a_loop() -> Void {
    let mut i = 0_u64
    loop i < 2_u64 and mk_opt(750_u64 + i) is Some(val as y) {
        i = i + 1_u64
    }
    std::console::println("after loop")
}

cls Guarded2 { !public a: Noisy }

sup Guarded2 ext std::ops::drop::Drop {
    fun drop(self) -> Void { std::console::println("Guarded2.drop") }
}

fun look(x: &Noisy) -> Void { }

# A destructor of its own: at its end "self" is dropped field by field, so the field's container needs its destructor
# though nothing else in the program drops a "Vec[Guarded2]".
cls HoldsVec { !public v: Vec[Guarded2] }

sup HoldsVec ext std::ops::drop::Drop {
    fun drop(self) -> Void { std::console::println("HoldsVec.drop") }
}

fun container_in_own_drop() -> Void {
    let mut v = Vec[Guarded2]::new()
    v.append(Guarded2(a=Noisy(n=800_u64)))
    let h = HoldsVec(v=v)
}

fun borrowed_field_of_temporary() -> Void {
    look(&Guarded2(a=Noisy(n=730_u64)).a)
    std::console::println("after borrow")
    let n = Guarded2(a=Noisy(n=731_u64)).a.n
    std::console::println("after copy")
}

cls Named2 {
    !public name: Noisy
    !public id: S32
}

fun case_over_temporary_shape() -> Void {
    case Named2(name=Noisy(n=740_u64), id=1) of {
        is Named2(id=1, ..) { std::console::println("matched") }
        else { std::console::println("else") }
    }
}

fun reassign_partial() -> Void {
    let mut p = Pair2(a=Noisy(n=480_u64), b=Noisy(n=481_u64))
    let a = p.a
    p = Pair2(a=Noisy(n=482_u64), b=Noisy(n=483_u64))
    std::console::println("reassigned")
}

fun guard_moves(k: Opt[U64], n: U64) -> Void {
    let x = Noisy(n=n)
    case k of {
        is Some(val) and eats(x) { std::console::println("guarded") }
        else { std::console::println("else") }
    }
    std::console::println("after case")
}

fun loop_exit() -> Void {
    let x = Noisy(n=390_u64)
    let mut i = 0_u64
    loop i < 3_u64 {
        case i == 1_u64 {
            take(x)
            exit
        }
        i += 1_u64
    }
    std::console::println("after loop")
}

fun loop_condition_ends() -> Void {
    let x = Noisy(n=391_u64)
    let mut i = 0_u64
    loop i < 1_u64 {
        case i == 5_u64 {
            take(x)
            exit
        }
        i += 1_u64
    }
    std::console::println("after loop")
}

fun condition_temporary() -> Void {
    let mut i = 0_u64
    loop small(&mk(500_u64 + i)) { i += 1_u64 }
    std::console::println("after loop")
}

fun case_temporary() -> Void {
    case mk(420_u64) of {
        is Noisy(n=1_u64) { std::console::println("one") }
        else { std::console::println("kept") }
    }
}

fun own_drop() -> Void {
    let d = DropsOwn(inner=Noisy(n=400_u64))
}

fun main() -> Void {
    std::console::println("scope end")
    scope_end()
    std::console::println("early return")
    early(true)
    early(false)
    std::console::println("overwrite")
    overwrite()
    std::console::println("field overwrite")
    field_overwrite()
    std::console::println("borrowed temporary")
    borrowed_temporary()
    std::console::println("part of a temporary")
    part_of_temporary()
    std::console::println("skipped destructure part")
    skipped_part()
    std::console::println("skipped inherited part")
    skipped_inherited()
    std::console::println("discarded temporary")
    discarded()
    std::console::println("is binding")
    is_binding()
    std::console::println("join, taken")
    join(true, 380_u64)
    std::console::println("join, kept")
    join(false, 381_u64)
    std::console::println("guard moves, guard ran")
    guard_moves(Some(val=1_u64), 430_u64)
    std::console::println("guard moves, no match")
    guard_moves(None, 431_u64)
    std::console::println("swap")
    swap()
    std::console::println("discarded block")
    discarded_block()
    std::console::println("field chain off a temporary")
    field_chain()
    std::console::println("short circuit, right side runs")
    short_circuit(true, 470_u64)
    std::console::println("short circuit, right side skipped")
    short_circuit(false, 471_u64)
    std::console::println("reassign a partly moved value")
    reassign_partial()
    std::console::println("guard temporary, guard runs")
    guard_temporary(Some(val=510_u64))
    std::console::println("guard temporary, no match")
    guard_temporary(None)
    std::console::println("closure temporary")
    closure_temporary()
    std::console::println("closure captures")
    closure_captures()
    std::console::println("closure returning its capture")
    closure_returns_capture()
    std::console::println("skip pattern on a type with its own drop")
    case_skip_on_drop_type()
    std::console::println("compared operand borrowed")
    case_compare_borrows(539_u64)
    case_compare_borrows(540_u64)
    std::console::println("skip holding a value")
    skip_holding_a_value()
    exit_skip_holding_a_value()
    std::console::println("field written through a narrowed subject")
    narrowed_field_overwrite()
    std::console::println("tuple holding a void")
    void_tuple()
    std::console::println("loop body ending on a place")
    loop_trailing_place()
    std::console::println("taken apart")
    taken_apart()
    std::console::println("taken apart on one path")
    taken_apart_on_one_path(true)
    std::console::println("kept whole on the other")
    taken_apart_on_one_path(false)
    std::console::println("vector of boxes nothing else drops")
    vec_of_boxes()
    std::console::println("is, binding a view, matched")
    is_bare(Some(val=Noisy(n=700_u64)))
    std::console::println("is, binding a view, not matched")
    is_bare(None)
    std::console::println("is, binding moved")
    is_moves_binding(Some(val=Noisy(n=710_u64)))
    is_moves_binding(None)
    std::console::println("is over a temporary")
    is_temporary_subject()
    std::console::println("is over a temporary, right of and/or")
    is_on_the_right(false)
    is_on_the_right(true)
    is_on_the_right_in_a_loop()
    std::console::println("is right of and, read further along the chain")
    is_on_the_right_read_further_on(false)
    is_on_the_right_read_further_on(true)
    std::console::println("is right of a condition's and, read in the body")
    is_on_the_right_read_in_the_body(999_u64)
    is_on_the_right_read_in_the_body(781_u64)
    is_on_the_right_read_in_a_case_branch(false, 791_u64)
    is_on_the_right_read_in_a_case_branch(true, 790_u64)
    is_on_the_right_read_in_a_case_branch(true, 792_u64)
    std::console::println("reassigned then moved in a loop, two trips and none")
    reassigned_then_moved_in_a_loop(2_u64)
    reassigned_then_moved_in_a_loop(0_u64)
    std::console::println("exit exit from an inner loop checked twice")
    exit_two_loops(true, true, true)
    exit_two_loops(true, false, false)
    std::console::println("a parenthesised place")
    parenthesised_place()
    std::console::println("one field disagreed at a join")
    one_field_disagreed(true)
    one_field_disagreed(false)
    std::console::println("forwarded off a temporary")
    forwarded_off_a_temporary()
    std::console::println("overwrite beside a maybe-moved field")
    overwrite_beside_a_maybe_moved_field(true)
    overwrite_beside_a_maybe_moved_field(false)
    std::console::println("a temporary variant subject")
    case_over_a_temporary_variant()
    std::console::println("a guard leaving early")
    let g1 = guard_leaves_early(true)
    let g2 = guard_leaves_early(false)
    std::console::println("a container field of a type with its own drop")
    container_in_own_drop()
    std::console::println("is in a guard, its temporary on each edge")
    guard_temporary(770_u64)
    guard_temporary(771_u64)
    std::console::println("field of a destructible temporary, borrowed")
    borrowed_field_of_temporary()
    std::console::println("case over a temporary, shape test")
    case_over_temporary_shape()
    std::console::println("loop exit")
    loop_exit()
    std::console::println("loop condition ends")
    loop_condition_ends()
    std::console::println("temporary in a loop condition")
    condition_temporary()
    std::console::println("case over a kept temporary")
    case_temporary()
    std::console::println("own drop, self left whole")
    own_drop()
    std::console::println("end")
}
SPP

read -r -d '' AFFINE_WANT <<'OUT'
scope end
dropped 300
early return
dropped 301
dropped 302
dropped 301
overwrite
dropped 310
after write
dropped 311
field overwrite
dropped 320
written
dropped 321
dropped 322
borrowed temporary
dropped 330
after statement
part of a temporary
dropped 341
after statement
dropped 340
skipped destructure part
after destructure
dropped 350
dropped 351
skipped inherited part
after destructure
dropped 353
dropped 352
dropped 354
discarded temporary
dropped 360
after
is binding
matched
dropped 370
after
join, taken
dropped 380
after case
join, kept
dropped 381
after case
guard moves, guard ran
dropped 430
else
after case
guard moves, no match
dropped 431
else
after case
swap
swapped
dropped 440
dropped 441
discarded block
after block
dropped 450
field chain off a temporary
dropped 461
after chain
dropped 460
short circuit, right side runs
dropped 470
after and
short circuit, right side skipped
after and
reassign a partly moved value
dropped 481
reassigned
dropped 480
dropped 483
dropped 482
guard temporary, guard runs
dropped 510
matched
guard temporary, no match
else
closure temporary
dropped 520
after call
closure captures
in closure
dropped 530
after call
in local closure
dropped 531
after local call
closure returning its capture
returned capture
returned parameter
dropped 533
dropped 532
skip pattern on a type with its own drop
bound a
dropped 537
after case
dropped 538
compared operand borrowed
equal
after compare
dropped 539
dropped 539
unequal
after compare
dropped 540
dropped 539
skip holding a value
dropped 542
dropped 543
dropped 544
after skip loop
dropped 546
dropped 547
after exit skip loop
field written through a narrowed subject
dropped 534
overwritten
dropped 536
dropped 535
tuple holding a void
built
dropped 540
loop body ending on a place
dropped 550
dropped 551
after loop
taken apart
closed
dropped 601
dropped 600
dropped 621
dropped 620
dropped 631
dropped 630
end of scope
Guarded.drop
dropped 641
dropped 640
dropped 610
dropped 611
taken apart on one path
dropped 651
dropped 650
after case
kept whole on the other
Guarded.drop
dropped 651
dropped 650
after case
vector of boxes nothing else drops
filled
dropped 660
dropped 661
is, binding a view, matched
after is
dropped 700
is, binding a view, not matched
after is
is, binding moved
dropped 710
after is
after is
is over a temporary
dropped 720
after is
dropped 721
after moving is
is over a temporary, right of and/or
after and
dropped 741
after or
dropped 740
after and
after or
dropped 750
dropped 751
after loop
is right of and, read further along the chain
after the chain
dropped 760
after the chain
is right of a condition's and, read in the body
body
dropped 780
body
dropped 781
body
dropped 782
after loop
body
dropped 780
dropped 781
after loop
case false
dropped 790
case false
case true
dropped 792
reassigned then moved in a loop, two trips and none
dropped 810
dropped 811
dropped 812
after loop
dropped 810
after loop
exit exit from an inner loop checked twice
dropped 820
after loops
dropped 820
after loops
a parenthesised place
dropped 831
after parens
dropped 830
one field disagreed at a join
dropped 840
after the join
dropped 841
dropped 842
dropped 840
after the join
dropped 841
dropped 842
forwarded off a temporary
Forwarder.drop
after the statement
overwrite beside a maybe-moved field
dropped 851
dropped 850
after the write
dropped 852
dropped 853
dropped 851
dropped 850
after the write
dropped 852
dropped 853
a temporary variant subject
matched
dropped 860
after the case
a guard leaving early
guard held
dropped 870
dropped 870
a container field of a type with its own drop
HoldsVec.drop
Guarded2.drop
dropped 800
is in a guard, its temporary on each edge
dropped 770
guard false
guard true
dropped 771
field of a destructible temporary, borrowed
Guarded2.drop
dropped 730
after borrow
Guarded2.drop
dropped 731
after copy
case over a temporary, shape test
matched
dropped 740
loop exit
dropped 390
after loop
loop condition ends
dropped 391
after loop
temporary in a loop condition
dropped 500
dropped 501
dropped 502
after loop
case over a kept temporary
kept
dropped 420
own drop, self left whole
own drop
dropped 400
end
OUT

# A "GenOnce" whose body holds a "Drop" value across its "gen" (N14.16): one yielding by value finishes when its value
# is read, dropping what it owns there; one yielding a borrow keeps its frame while the borrow is used, and drops what
# it owns when the scope holding the borrow ends.
read -r -d '' GEN_ONCE <<'SPP'
cls Noisy {
    !public n: U64
}

sup Noisy ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        let s = Str::from(self.n)
        std::console::print("dropped ")
        std::console::println(&s)
        std::mem::ops::drop(s)
        let Noisy(..) = self
    }
}

cls Holder {
    !public v: U64
}

sup Holder {
    !public cor get(&self) -> std::generator::GenOnce[&U64] {
        let guard = Noisy(n=1_u64)
        gen &self.v
    }

    !public cor take(&self) -> std::generator::GenOnce[U64] {
        let guard = Noisy(n=2_u64)
        gen self.v.clone()
    }
}

fun main() -> Void {
    let h = Holder(v=5_u64)
    {
        let r = h.get()
        let c = r.clone()
        std::console::println("read borrowed {}", c)
    }
    std::console::println("after borrowed")
    {
        let x = h.take()
        std::console::println("read value {}", x)
    }
    std::console::println("after value")
}
SPP

read -r -d '' GEN_ONCE_WANT <<'OUT'
read borrowed 5
dropped 1
after borrowed
dropped 2
read value 5
after value
OUT

# The same frames at their edges: a borrow into what the body built, from a ramp kept out of line
# ("!std::llvm::no_inline", so the frame is the caller's buffer, not inlined away); a "ret" and an "exit" between
# the read and the end of the scope, which finish the frame on the way out; a loop body reading both kinds each
# iteration, each frame finished before the next.
read -r -d '' GEN_ONCE_EDGES <<'SPP'
cls Noisy {
    !public n: U64
}

sup Noisy ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        let s = Str::from(self.n)
        std::console::print("dropped ")
        std::console::println(&s)
        std::mem::ops::drop(s)
        let Noisy(..) = self
    }
}

cls Holder {
    !public v: U64
}

sup Holder {
    !public cor get(&self) -> std::generator::GenOnce[&U64] {
        let guard = Noisy(n=1_u64)
        gen &self.v
    }

    !public cor take(&self) -> std::generator::GenOnce[U64] {
        let guard = Noisy(n=2_u64)
        gen self.v.clone()
    }

    !public
    !std::llvm::no_inline
    cor view(&self) -> std::generator::GenOnce[&Noisy] {
        let local = Noisy(n=self.v + 5_u64)
        gen &local
    }
}

fun from_frame(h: &Holder) -> Void {
    let r = h.view()
    std::console::println("read frame {}", r.n.clone())
}

fun early_ret(h: &Holder, flag: Bool) -> Void {
    let r = h.get()
    std::console::println("early read {}", r.clone())
    case flag { ret }
    std::console::println("not taken")
}

fun early_exit(h: &Holder) -> Void {
    loop true {
        let r = h.get()
        std::console::println("loop read {}", r.clone())
        exit
    }
    std::console::println("after exit")
}

fun each_iteration(h: &Holder) -> Void {
    let mut i = 0_u64
    loop i < 3_u64 {
        let x = h.take()
        let r = h.get()
        std::console::println("iteration {} {}", x, r.clone())
        i = i + 1_u64
    }
}

fun main() -> Void {
    let h = Holder(v=5_u64)
    from_frame(&h)
    std::console::println("after frame")
    early_ret(&h, true)
    std::console::println("after ret")
    early_ret(&h, false)
    std::console::println("after fallthrough")
    early_exit(&h)
    each_iteration(&h)
    std::console::println("end")
}
SPP

read -r -d '' GEN_ONCE_EDGES_WANT <<'OUT'
read frame 10
dropped 10
after frame
early read 5
dropped 1
after ret
early read 5
not taken
dropped 1
after fallthrough
loop read 5
dropped 1
after exit
dropped 2
iteration 5 5
dropped 1
dropped 2
iteration 5 5
dropped 1
dropped 2
iteration 5 5
dropped 1
end
OUT

# A "GenOnce" frame given to a binding declared outside a loop and reassigned in it: each iteration's frame is
# finished when the next replaces it, the last with the binding's scope; a loop running no times finishes none.
read -r -d '' GEN_ONCE_REASSIGNED <<'SPP'
cls Noisy {
    !public n: U64
}

sup Noisy ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        let s = Str::from(self.n)
        std::console::print("dropped ")
        std::console::println(&s)
        std::mem::ops::drop(s)
        let Noisy(..) = self
    }
}

cls Holder {
    !public v: U64
}

sup Holder {
    !public
    !std::llvm::no_inline
    cor view(&self, n: U64) -> std::generator::GenOnce[&Noisy] {
        let local = Noisy(n=n)
        gen &local
    }
}

fun reassigned(h: &Holder, count: U64) -> Void {
    let mut a = h.view(9_u64)
    let mut i = 0_u64
    loop i < count {
        a = h.view(i)
        std::console::println("read {}", a.n.clone())
        i = i + 1_u64
    }
    std::console::println("after loop")
}

fun main() -> Void {
    let h = Holder(v=5_u64)
    reassigned(&h, 3_u64)
    reassigned(&h, 0_u64)
    std::console::println("end")
}
SPP

read -r -d '' GEN_ONCE_REASSIGNED_WANT <<'OUT'
read 0
dropped 0
read 1
dropped 1
read 2
after loop
dropped 2
dropped 9
after loop
dropped 9
end
OUT

# A write through a value worked out ("v[mut i]", a call) drops what it writes over, as one through a name does, and what
# working it out moved is not dropped again.
read -r -d '' WRITES <<'SPP'
use std::console::println

cls Noisy {
    !public n: S32
}

sup Noisy ext std::ops::drop::Drop {
    fun drop(self) -> Void { println("dropped {}", self.n) }
}

cls Holder {
    !public x: Noisy
}

fun index_of(x: Noisy) -> USize {
    ret 0_uz
}

fun main() -> Void {
    let mut v = Vec[Holder]::new()
    v.append(Holder(x=Noisy(n=1)))
    v[mut 0_uz].x = Noisy(n=2)
    println("field written")
    v[mut 0_uz]@ = Holder(x=Noisy(n=3))
    println("element written")
    let i = Noisy(n=9)
    v[mut index_of(i)].x = Noisy(n=4)
    println("done")
}
SPP

read -r -d '' WRITES_WANT <<'OUT'
dropped 1
field written
dropped 2
element written
dropped 9
dropped 3
done
dropped 4
OUT

# An exit drops what an unfinished value holds, newest first, before the scopes it leaves. That each part is dropped once
# is check-ownership's.
read -r -d '' HELD <<'SPP'
use std::console::println

cls Noisy {
    !public n: S32
}

sup Noisy ext std::ops::drop::Drop {
    fun drop(self) -> Void { println("dropped {}", self.n) }
}

fun make(n: S32) -> Noisy { ret Noisy(n=n) }
fun two(a: Noisy, b: Noisy, n: S32) -> S32 { ret n }

fun leaves(o: Opt[S32]) -> Opt[S32] {
    let a = make(1)
    let b = make(2)
    let r = two(make(3), b, {
        let t = make(4)
        two(a, make(5), o?)
    })
    ret None
}

fun main() -> Void { leaves(None) }
SPP

read -r -d '' HELD_WANT <<'OUT'
dropped 5
dropped 1
dropped 2
dropped 3
dropped 4
OUT

# A parameter written as a pattern takes its argument apart: each name has its part's value, in an instance, a closure, a
# method and a coroutine too, and what the pattern skips is dropped by the function. It read zeroes, and dropped nothing.
read -r -d '' PATTERNS <<'SPP'
use std::console::println

cls Noisy {
    !public n: S32
}

sup Noisy ext std::ops::drop::Drop {
    fun drop(self) -> Void { println("dropped {}", self.n) }
}

cls Pair {
    !public x: S32
    !public y: Noisy
}

cls Scale {
    !public k: S32
}

sup Scale {
    !public
    fun apply(&self, (a, b): (S32, S32), c: S32) -> S32 { ret self.k * a + b + c }
}

fun taken((v, i): (Vec[S32], USize)) -> S32 { ret v[i]@ }

fun swap[T]((a, b): (T, T)) -> (T, T) { ret (b, a) }

fun object(Pair(x, y): Pair) -> S32 { ret x + y.n }

fun skipped((a, _): (S32, Noisy)) -> S32 { ret a }

fun rest((a, ..others): (S32, S32, S32)) -> S32 { ret a + others.0 * others.1 }

fun changed((mut a, b): (S32, S32)) -> S32 {
    a += b
    ret a
}

fun array([a, _, c]: Arr[S32, 3_uz]) -> S32 { ret a * 10 + c }

fun optional(z: S32, (a, b): (S32, S32) = (3, 4)) -> S32 { ret z + a * b }

cor yields((a, y): (S32, Noisy)) -> Gen[S32] {
    gen a
    gen y.n
}

fun main() -> Void {
    println("{}", taken((Vec[S32]::from(&[1, 2, 3]), 1_uz)))
    let (p, q) = swap((1, 2))
    let (r, s) = swap((true, false))
    println("{} {} {} {}", p, q, r, s)
    println("{}", object(Pair(x=5, y=Noisy(n=7))))
    println("{}", skipped((1, Noisy(n=2))))
    println("{} {} {}", rest((1, 2, 3)), changed((1, 2)), array([1, 2, 3]))
    println("{} {}", optional(1), optional(1, (5, 6)))
    println("{}", Scale(k=2).apply((3, 4), 5))
    let closure = |(a, b): (S32, S32)| a * 10 + b
    println("{}", closure((1, 2)))
    loop x in yields((8, Noisy(n=9))) { println("{}", x) }
    let unused = yields((1, Noisy(n=3)))
    std::mem::ops::drop(unused)
    println("done")
}
SPP

read -r -d '' PATTERNS_WANT <<'OUT'
2
2 1 false true
dropped 7
12
dropped 2
1
7 3 13
13 31
15
12
8
9
dropped 9
dropped 3
done
OUT

# An array with an element moved on only some paths: the others drop that element where the paths meet, and the rest are
# dropped once, at the scope's end. Only element 0 counted as the rest, so any other was dropped at both. And a part left
# in an element a destructure took apart is dropped by its own destructor, which nothing else here instantiates: past
# element 0 it was never run.
read -r -d '' ARRAY_JOINS <<'SPP'
cls Noisy { !public n: U64 }

sup Noisy ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        std::console::println("dropped {}", self.n)
        let Noisy(..) = self
    }
}

cls Pair {
    !public a: Noisy
    !public b: Noisy
}

cls Holder { !public xs: [Noisy; 3_uz] }

fun mk(n: U64) -> Noisy { ret Noisy(n=n) }

fun eat(x: Noisy) -> Void { std::console::println("ate {}", x.n) }

fun first(b: Bool) -> Void {
    let a = [mk(1_u64), mk(2_u64), mk(3_u64)]
    case b { eat(a.0) }
    std::console::println("met")
}

fun middle(b: Bool) -> Void {
    let a = [mk(1_u64), mk(2_u64), mk(3_u64)]
    case b { eat(a.1) }
    std::console::println("met")
}

fun either(b: Bool) -> Void {
    let a = [mk(1_u64), mk(2_u64), mk(3_u64)]
    case b { eat(a.1) } else { eat(a.2) }
    std::console::println("met")
}

fun part_of_one(b: Bool) -> Void {
    let a = [Pair(a=mk(1_u64), b=mk(2_u64)), Pair(a=mk(3_u64), b=mk(4_u64))]
    case b { eat(a.1.b) }
    std::console::println("met")
}

fun nested(b: Bool) -> Void {
    let a = [[mk(1_u64), mk(2_u64)], [mk(3_u64), mk(4_u64)]]
    case b { eat(a.0.1) }
    std::console::println("met")
}

fun in_object(b: Bool) -> Void {
    let h = Holder(xs=[mk(1_u64), mk(2_u64), mk(3_u64)])
    case b { eat(h.xs.2) }
    std::console::println("met")
}

cls Wrap[T] { !public x: T }

sup [T] Wrap[T] ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        std::console::println("dropped wrap")
        let Wrap(..) = self
    }
}

sup [T] Wrap[T] {
    !public fun take(self) -> T {
        let Wrap(x) = self
        ret x
    }
}

cls Split {
    !public v: Wrap[U64]
    !public m: U64
}

sup Split ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        let Split(v, m) = self
        std::console::println("dropped split {} {}", m, v.take())
    }
}

sup Split {
    !public fun last(xs: [Split; 2_uz]) -> U64 {
        let [_, Split(m, ..)] = xs
        ret m
    }
}

fun main() -> Void {
    std::console::println("first")
    first(false)
    first(true)
    std::console::println("middle")
    middle(false)
    middle(true)
    std::console::println("either")
    either(false)
    either(true)
    std::console::println("part of one")
    part_of_one(false)
    part_of_one(true)
    std::console::println("nested")
    nested(false)
    nested(true)
    std::console::println("in object")
    in_object(false)
    in_object(true)
    std::console::println("taken apart")
    std::console::println("{}", Split::last([Split(v=Wrap(x=7_u64), m=7_u64), Split(v=Wrap(x=8_u64), m=8_u64)]))
}
SPP

read -r -d '' ARRAY_JOINS_WANT <<'OUT'
first
dropped 1
met
dropped 3
dropped 2
ate 1
dropped 1
met
dropped 3
dropped 2
middle
dropped 2
met
dropped 3
dropped 1
ate 2
dropped 2
met
dropped 3
dropped 1
either
ate 3
dropped 3
dropped 2
met
dropped 1
ate 2
dropped 2
dropped 3
met
dropped 1
part of one
dropped 4
met
dropped 3
dropped 2
dropped 1
ate 4
dropped 4
met
dropped 3
dropped 2
dropped 1
nested
dropped 2
met
dropped 4
dropped 3
dropped 1
ate 2
dropped 2
met
dropped 4
dropped 3
dropped 1
in object
dropped 3
met
dropped 2
dropped 1
ate 3
dropped 3
met
dropped 2
dropped 1
taken apart
dropped wrap
dropped split 7 7
8
OUT

# A method called "drop" that is not the destructor (it takes more than "self") ends with "self" dropped as any other
# method does. It went by the name, so "self" lost its parts and never ran its own destructor.
read -r -d '' NAMED_DROP <<'SPP'
cls Noisy { !public n: U64 }

sup Noisy ext std::ops::drop::Drop {
    fun drop(self) -> Void {
        std::console::println("dropped {}", self.n)
        let Noisy(..) = self
    }
}

cls Holder { !public x: Noisy }

sup Holder ext std::ops::drop::Drop {
    fun drop(self) -> Void { std::console::println("dropped holder") }
}

sup Holder {
    !public fun lose(self, k: U64) -> Void { std::console::println("lose {}", k) }
    !public fun drop(self, k: U64) -> Void { std::console::println("drop {}", k) }
    !public fun drop(self, k: Bool) -> Void {
        case k { ret }
        std::console::println("not k")
    }
}

cls Wrap[T] { !public x: T }

sup [T] Wrap[T] {
    !public fun drop(self, k: U64) -> Void { std::console::println("drop {}", k) }
}

sup [T] Wrap[T] ext std::ops::drop::Drop {
    fun drop(self) -> Void { std::console::println("dropped wrap") }
}

fun holder(n: U64) -> Holder { ret Holder(x=Noisy(n=n)) }

fun main() -> Void {
    holder(1_u64).lose(1_u64)
    holder(2_u64).drop(2_u64)
    let h = holder(3_u64)
    h.drop(true)
    holder(4_u64).drop(false)
    Wrap(x=Noisy(n=5_u64)).drop(5_u64)
    std::mem::ops::drop(holder(6_u64))
}
SPP

read -r -d '' NAMED_DROP_WANT <<'OUT'
lose 1
dropped holder
dropped 1
drop 2
dropped holder
dropped 2
dropped holder
dropped 3
not k
dropped holder
dropped 4
drop 5
dropped wrap
dropped 5
dropped holder
dropped 6
OUT

# Build "program" in both modes and run it, its output against "want".
check_program() {
    local name="$1" program="$2" want="$3" mode dir same
    for mode in dev rel; do
        dir="${WORK}/${name}-${mode}"
        new_project "${dir}"
        printf '%s\n' "${program}" > "${dir}/src/main.spp"
        if ! build_project "${name} [${mode}]" "${dir}" "${mode}"; then
            failures=$((failures + 1))
            continue
        fi
        run_exe "${EXE}" "${dir}/run.log"
        grep -v '^  #[0-9]' "${dir}/run.log" > "${dir}/got.log"
        diff -u --label want --label got <(printf '%s\n' "${want}") "${dir}/got.log" > "${dir}/run.diff"
        same=$?
        if (( RC != 0 || same != 0 )); then
            fail "${name} [${mode}]: destructors ran differently (exit ${RC})" "${dir}/run.diff"
        else
            ok "${name} [${mode}]"
        fi
    done
}

check_program drops "${PROGRAM}" "${WANT}"
check_program affine-drops "${AFFINE}" "${AFFINE_WANT}"
check_program gen-once-drops "${GEN_ONCE}" "${GEN_ONCE_WANT}"
check_program gen-once-edges "${GEN_ONCE_EDGES}" "${GEN_ONCE_EDGES_WANT}"
check_program computed-writes "${WRITES}" "${WRITES_WANT}"
check_program param-patterns "${PATTERNS}" "${PATTERNS_WANT}"
check_program held-order "${HELD}" "${HELD_WANT}"
check_program gen-once-reassigned "${GEN_ONCE_REASSIGNED}" "${GEN_ONCE_REASSIGNED_WANT}"
check_program array-joins "${ARRAY_JOINS}" "${ARRAY_JOINS_WANT}"
check_program named-drop "${NAMED_DROP}" "${NAMED_DROP_WANT}"

finish

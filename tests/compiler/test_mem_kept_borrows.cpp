#include "test_macros.hpp"

// What a call is given can outlive the call: in its result, or in a "&mut" argument of a type that can hold a borrow
// ("v.append(c)"). What was borrowed has to outlive that (bugs 166 and 167).

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_closure_in_a_longer_lived_vec,
  SppBorrowLifetimeIncreaseError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Void {
    let mut v = Vec[FunRef[(S32,), S32]]::new()
    {
      let a = N(n=1_s32)
      v.append(|x: S32 caps &a| -> S32 { ret x + a.n })
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_named_closure_in_a_longer_lived_vec,
  SppBorrowLifetimeIncreaseError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Void {
    let mut v = Vec[FunRef[(S32,), S32]]::new()
    {
      let a = N(n=1_s32)
      let c = |x: S32 caps &a| -> S32 { ret x + a.n }
      v.append(c)
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_nested_closure_in_a_longer_lived_vec,
  SppBorrowLifetimeIncreaseError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Void {
    let mut v = Vec[FunRef[(S32,), S32]]::new()
    {
      let a = N(n=1_s32)
      v.append(keeps(|x: S32 caps &a| -> S32 { ret x + a.n }))
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_generator_in_a_longer_lived_vec,
  SppBorrowLifetimeIncreaseError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Void {
    let mut v = Vec[Gen[S32]]::new()
    {
      let a = N(n=1_s32)
      v.append(yields(&a))
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_closure_put_in_a_longer_lived_object,
  SppBorrowLifetimeIncreaseError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Void {
    let mut h = Holds(f=one)
    {
      let a = N(n=1_s32)
      put(&mut h, |x: S32 caps &a| -> S32 { ret x + a.n })
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_generator_over_a_temporary_in_a_longer_lived_vec,
  SppBorrowLifetimeIncreaseError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Void {
    let mut v = Vec[Gen[S32]]::new()
    {
      let i = 0_s32
      v.append(yields(&N(n=i)))
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_moving_what_a_closure_in_a_vec_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Void {
    let a = N(n=1_s32)
    let mut v = Vec[FunRef[(S32,), S32]]::new()
    v.append(|x: S32 caps &a| -> S32 { ret x + a.n })
    std::mem::ops::drop(a)
    (v[0_uz])(1_s32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_returning_a_vec_holding_a_closure,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Vec[FunRef[(S32,), S32]] {
    let a = N(n=1_s32)
    let mut v = Vec[FunRef[(S32,), S32]]::new()
    v.append(|x: S32 caps &a| -> S32 { ret x + a.n })
    ret v
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_returning_a_generator_over_a_temporary,
  SppSecondClassBorrowViolationError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Gen[S32] {
    ret yields(&N(n=1_s32))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_returning_a_held_generator_over_a_temporary,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Gen[S32] {
    let g = yields(&N(n=1_s32))
    ret g
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_closure_in_a_vec_beside_what_it_borrows, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Void {
    let a = N(n=1_s32)
    let mut v = Vec[FunRef[(S32,), S32]]::new()
    v.append(|x: S32 caps &a| -> S32 { ret x + a.n })
    v.append(one)
    (v[0_uz])(a.n)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_generators_over_elements_put_in_a_vec_round_a_loop,
  SppBorrowLifetimeIncreaseError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f(ps: &Vec[N]) -> Void {
    let mut v = Vec[Gen[S32]]::new()
    let mut i = 0_uz
    loop i < 2_uz {
      v.append(yields(&ps[i]))
      i += 1_uz
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_closures_over_one_value_put_in_a_vec_round_a_loop, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Void {
    let a = N(n=1_s32)
    let mut v = Vec[FunRef[(S32,), S32]]::new()
    let mut i = 0_uz
    loop i < 2_uz {
      v.append(|x: S32 caps &a| -> S32 { ret x + a.n })
      i += 1_uz
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_moving_what_a_call_only_read, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun size(v: &mut Vec[FunRef[(S32,), S32]], n: &N) -> Void { }
  fun f() -> Void {
    let a = N(n=1_s32)
    let mut v = Vec[FunRef[(S32,), S32]]::new()
    size(&mut v, &a)
    std::mem::ops::drop(a)
    v.append(one)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_value_in_a_vec_that_holds_no_borrow, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun f() -> Void {
    let mut v = Vec[S32]::new()
    {
      let a = N(n=1_s32)
      v.append(keeps(|x: S32 caps &a| -> S32 { ret x + a.n })(1_s32))
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_keeping_a_generator_over_a_temporary, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun size_of_n(n: &N) -> S32 { ret n.n }
  fun f() -> Void {
    let g = yields(&N(n=1_s32))
    loop x in g { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_keeping_a_nested_generator_over_a_temporary, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun size_of_n(n: &N) -> S32 { ret n.n }
  fun f() -> Void {
    let g = id(yields(&N(n=1_s32)))
    loop x in g { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_keeping_a_future_over_a_temporary, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  cls Holds {
    !public
    f: FunRef[(S32,), S32]
  }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun id(g: Gen[S32]) -> Gen[S32] { ret g }
  fun keeps(f: FunRef[(S32,), S32]) -> FunRef[(S32,), S32] { ret f }
  fun put(h: &mut Holds, f: FunRef[(S32,), S32]) -> Void { h.f = f }
  fun one(x: S32) -> S32 { ret x }
  fun size_of_n(n: &N) -> S32 { ret n.n }
  fun f() -> Void {
    let t = async size_of_n(&N(n=1_s32))
    t.await
  }
)");

// A closure in parentheses holds what it captures as one without them does.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_parenthesised_closure_beside_what_it_borrows,
  SppMemoryOverlapUsageError, R"(
  fun take(f: FunMov[(), Void], x: &mut S32) -> Void { f() }
  fun f() -> Void {
    let mut x = 1_s32
    take((|caps &mut x| { x@ = 2_s32 }), &mut x)
  }
)");

// A holder moved into a call hands its borrows on with it.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_moving_a_vec_of_borrowing_closures_into_a_call, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    run_all(fs)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_consuming_a_vec_of_borrowing_closures_in_a_loop, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    loop g in fs.iter_mov() { let r = g(1_s32) }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_using_what_a_consumed_vec_borrowed, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    run_all(fs)
    gone(a)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_moving_a_generator_holding_a_borrow_into_a_call, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let n = N(n=1_s32)
    let g = yields(&n)
    use_gen(g)
    gone_n(n)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_moving_what_a_vec_passed_through_a_call_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    let gs = same(fs)
    gone(a)
    run_all(gs)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_returning_a_vec_of_borrowing_closures_through_a_call,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Vec[FunMov[(S32,), S32]] {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    ret same(fs)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_returning_a_generator_through_a_call,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Gen[S32] {
    let n = N(n=1_s32)
    let g = yields(&n)
    ret same_gen(g)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_a_vec_passed_through_a_call_outliving_what_it_borrows,
  SppBorrowLifetimeIncreaseError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let mut gs = Vec[FunMov[(S32,), S32]]::new()
    {
      let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
      gs = same(fs)
    }
    run_all(gs)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_moving_a_vec_beside_a_mutable_borrow_of_what_it_borrows,
  SppMemoryOverlapUsageError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let mut a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    beside(fs, &mut a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_a_vec_moved_into_a_longer_lived_vec,
  SppBorrowLifetimeIncreaseError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let mut all = Vec[Vec[FunMov[(S32,), S32]]]::new()
    {
      let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
      all.append(fs)
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_moving_a_vec_of_borrowing_closures_twice,
  SppUninitializedMemoryUseError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    run_all(fs)
    run_all(fs)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_moving_a_mutably_borrowing_closure_into_a_call, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let mut x = 1_s32
    let c = |caps &mut x| { x@ = 2_s32 }
    call(c)
    x = 3_s32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_moving_a_generator_after_what_it_borrows_is_gone,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let n = N(n=1_s32)
    let g = yields(&n)
    gone_n(n)
    use_gen(g)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_moving_a_closure_after_what_it_borrows_is_borrowed_again,
  SppMemoryOverlapUsageError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let mut x = 1_s32
    let c = |caps &mut x| { x@ = 2_s32 }
    bump(&mut x)
    call(c)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_overwriting_what_a_vec_consumed_by_a_loop_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let mut a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    loop g in fs.iter_mov() {
      a = Adds(k=2_s32)
      let r = g(1_s32)
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_borrowing_what_a_closure_passed_through_a_call_holds,
  SppMemoryOverlapUsageError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let mut x = 1_s32
    let c = |caps &mut x| { x@ = 2_s32 }
    let d = keep(c)
    bump(&mut x)
    call(d)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_a_holder_read_in_the_same_call_it_is_moved_into,
  SppUninitializedMemoryUseError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    both(run_all_s(fs), fs)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_a_named_mutably_borrowing_closure_given_to_a_thread,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let mut x = 1_s32
    let c = |caps &mut x| { x@ = 2_s32 }
    let h = std::threading::thread::spawn(c)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_moving_what_an_iterator_over_a_vec_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    let mut it = fs.iter_mov()
    gone(a)
    loop g in it { let r = g(1_s32) }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_moving_what_a_closure_taken_off_an_iterator_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    loop g in fs.iter_mov() {
      gone(a)
      let r = g(1_s32)
      ret
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_returning_an_iterator_mapping_with_a_borrowed_local,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f(v: Vec[S32]) -> std::iterator::Iterator[S32] {
    let k = 1_s32
    ret v.iter_mov().map(|x: S32 caps &k| -> S32 { ret x + k@ })
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_an_iterator_beside_a_mutable_borrow_it_holds,
  SppMemoryOverlapUsageError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  cor its(x: &mut S32) -> std::iterator::Iterator[S32] { gen 1_s32 }
  fun h(x: &mut S32, g: std::iterator::Iterator[S32]) -> Void { }
  fun f() -> Void {
    let mut x = 1_s32
    h(&mut x, its(&mut x))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_an_iterator_mapping_with_a_borrowed_local, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let k = 1_s32
    let mut v = Vec[S32]::new()
    v.append(1_s32)
    loop y in v.iter_mov().map(|x: S32 caps &k| -> S32 { ret x + k@ }) { }
    let d = k
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_moving_what_a_resumed_closure_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    let mut it = fs.iter_mov()
    let c = it.res()
    gone(a)
    let d = c
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_a_closure_taken_off_an_iterator_kept_past_what_it_borrows,
  SppBorrowLifetimeIncreaseError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let mut all = Vec[FunMov[(S32,), S32]]::new()
    {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
      loop g in fs.iter_mov() { all.append(g) }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_closures_taken_off_an_iterator_kept, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    let mut all = Vec[FunMov[(S32,), S32]]::new()
    loop g in fs.iter_mov() { all.append(g) }
    run_all(all)
    gone(a)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_a_vec_filled_in_a_loop_used_after_it, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    let mut i = 0_s32
    loop i < 2_s32 {
      fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
      i += 1_s32
    }
    run_all(fs)
    gone(a)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_a_vec_filled_in_a_branch_used_after_it, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f(b: Bool) -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    case b {
      fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    }
    run_all(fs)
    gone(a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_moving_what_a_vec_filled_in_a_branch_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f(b: Bool) -> Void {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    case b {
      fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
    }
    gone(a)
    run_all(fs)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_returning_a_vec_filled_in_a_loop,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Vec[FunMov[(S32,), S32]] {
    let a = Adds(k=1_s32)
    let mut fs = Vec[FunMov[(S32,), S32]]::new()
    let mut i = 0_s32
    loop i < 2_s32 {
      fs.append(|x: S32 caps &a| -> S32 { ret x + a.k })
      i += 1_s32
    }
    ret fs
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_a_borrowing_function_value_given_to_a_thread,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let n = N(n=1_s32)
    let e: FunMov[(), Void] = |caps &n| { let y = n.n }
    let h = std::threading::thread::spawn(e)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_a_borrowing_function_value_passed_through_a_call_to_a_thread,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun erase(f: FunMov[(), Void]) -> FunMov[(), Void] { ret f }
  cls Pool[T] { !public k: S32 }
  sup [T: std::threading::safe::ThreadSafe] Pool[T] { !public fun submit(&self, t: T) -> Void { } }
  fun f() -> Void {
    let n = N(n=1_s32)
    let e: FunMov[(), Void] = |caps &n| { let y = n.n }
    let g = erase(e)
    let h = std::threading::thread::spawn(g)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_a_temporary_borrowing_function_value_given_to_a_thread,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun erase(f: FunMov[(), Void]) -> FunMov[(), Void] { ret f }
  cls Pool[T] { !public k: S32 }
  sup [T: std::threading::safe::ThreadSafe] Pool[T] { !public fun submit(&self, t: T) -> Void { } }
  fun f() -> Void {
    let n = N(n=1_s32)
    let h = std::threading::thread::spawn(erase(|caps &n| { let y = n.n }))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_a_borrowing_function_value_given_to_a_thread_safe_block,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun erase(f: FunMov[(), Void]) -> FunMov[(), Void] { ret f }
  cls Pool[T] { !public k: S32 }
  sup [T: std::threading::safe::ThreadSafe] Pool[T] { !public fun submit(&self, t: T) -> Void { } }
  fun f() -> Void {
    let n = N(n=1_s32)
    let e: FunMov[(), Void] = |caps &n| { let y = n.n }
    let p = Pool[FunMov[(), Void]](k=1_s32)
    p.submit(e)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_an_owning_function_value_given_to_a_thread, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun f() -> Void {
    let n = N(n=1_s32)
    let e: FunMov[(), Void] = |caps n| { let y = n.n }
    let h = std::threading::thread::spawn(e)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_an_owning_function_value_given_to_a_thread_safe_block, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls N { !public n: S32 }
  cor yields(n: &N) -> Gen[S32] { gen n.n }
  fun run_all(fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun same(fs: Vec[FunMov[(S32,), S32]]) -> Vec[FunMov[(S32,), S32]] { ret fs }
  fun use_gen(g: Gen[S32]) -> Void { }
  fun same_gen(g: Gen[S32]) -> Gen[S32] { ret g }
  fun run_all_s(fs: Vec[FunMov[(S32,), S32]]) -> S32 { ret 1_s32 }
  fun both(n: S32, fs: Vec[FunMov[(S32,), S32]]) -> Void { }
  fun call(f: FunMov[(), Void]) -> Void { f() }
  fun keep[T](t: T) -> T { ret t }
  fun bump(x: &mut S32) -> Void { x@ += 1_s32 }
  fun gone(a: Adds) -> Void { }
  fun gone_n(n: N) -> Void { }
  fun beside(fs: Vec[FunMov[(S32,), S32]], a: &mut Adds) -> Void { }
  fun erase(f: FunMov[(), Void]) -> FunMov[(), Void] { ret f }
  cls Pool[T] { !public k: S32 }
  sup [T: std::threading::safe::ThreadSafe] Pool[T] { !public fun submit(&self, t: T) -> Void { } }
  fun f() -> Void {
    let n = N(n=1_s32)
    let e: FunMov[(), Void] = |caps n| { let y = n.n }
    let p = Pool[FunMov[(), Void]](k=1_s32)
    p.submit(e)
  }
)");

// What a future borrowed is held by what awaiting it gives, if that can hold a borrow: not only a generator.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_moving_what_an_awaited_closure_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  fun same(f: FunMov[(), Void]) -> FunMov[(), Void] { ret f }
  fun gone(n: N) -> Void { }
  fun f() -> Void {
    let n = N(n=1_s32)
    let t = async same(|caps &n| { let y = n.n })
    let c = t.await
    gone(n)
    c()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestKeptBorrows,
  test_invalid_returning_an_awaited_closure_over_a_local,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  fun same(f: FunMov[(), Void]) -> FunMov[(), Void] { ret f }
  fun f() -> FunMov[(), Void] {
    let n = N(n=1_s32)
    let t = async same(|caps &n| { let y = n.n })
    let c = t.await
    ret c
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_calling_an_awaited_closure_then_moving_what_it_borrows, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  fun same(f: FunMov[(), Void]) -> FunMov[(), Void] { ret f }
  fun gone(n: N) -> Void { }
  fun f() -> Void {
    let n = N(n=1_s32)
    let t = async same(|caps &n| { let y = n.n })
    let c = t.await
    c()
    gone(n)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestKeptBorrows,
  test_valid_moving_what_a_future_of_a_value_borrowed, R"(
  cls N {
    !public
    n: S32
  }
  sup N ext std::ops::drop::Drop { fun drop(self) -> Void { } }
  fun get(n: &N) -> S32 { ret n.n }
  fun gone(n: N) -> Void { }
  fun f() -> Void {
    let n = N(n=1_s32)
    let t = async get(&n)
    let c = t.await
    gone(n)
    let d = c
  }
)");

#include "test_macros.hpp"

// Every borrow held past the expression that made it is one loan, held by a symbol: a coroutine or future handle, a
// closure, the binding a yielded or indexed borrow is given. These pin the rules the loans share.

// A binding given a new value no longer holds what its old one borrowed: the second index borrow does not overlap
// the first.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_reassigned_borrow_releases_its_old_loan, R"(
  fun f() -> Void {
    let mut v = std::vector::Vec[S32]::new()
    {
      let mut a = v[mut 0_uz]
      a = v[mut 1_uz]
    }
  }
)");

// A handle holding loans cannot be moved, but writing over it drops the old handle before the write, which ends its
// loans with it.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_reassigning_a_handle_that_holds_borrows, R"(
  cor c(a: &Str) -> Gen[&StrView] {
    gen "0"
  }

  fun f() -> Void {
    let x = Str::from("1")
    let y = Str::from("2")
    {
      let mut h = c(&x)
      h = c(&y)
    }
  }
)");

// A borrow held on only one of the paths that met is released with its holder like any other, and leaves nothing
// behind to disagree about.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_borrow_held_on_one_path_released_with_its_holder, R"(
  cor c(a: &Str) -> Gen[&StrView] {
    gen "0"
  }

  fun f(b: Bool) -> Void {
    let x = Str::from("1")
    let y = Str::from("2")
    {
      let h: Gen[&StrView]
      case b {
        h = c(&x)
      }
      else {
        h = c(&y)
      }
    }
  }
)");

// A handle moved into another name carries its borrows with it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_handle_moved_by_assignment_keeps_its_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor c(a: &Str) -> Gen[&StrView] {
    gen "0"
  }

  fun f() -> Void {
    let x = Str::from("1")
    let h = c(&x)
    let h2: Gen[&StrView]
    h2 = h
    std::mem::ops::drop(x)
    let r = h2.res()
  }
)");

// A handle moved into another binding carries its borrows with it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_handle_moved_by_let_keeps_its_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor c(a: &Str) -> Gen[&StrView] {
    gen "0"
  }

  fun f() -> Void {
    let x = Str::from("1")
    let h = c(&x)
    let mut h2 = h
    std::mem::ops::drop(x)
    let r = h2.res()
  }
)");

// A handle destructured out of what holds it carries its borrows with it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_handle_destructured_keeps_its_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor c(a: &Str) -> Gen[&StrView] {
    gen "0"
  }

  fun f() -> Void {
    let x = Str::from("1")
    let p = (c(&x), 1)
    let (mut h, n) = p
    std::mem::ops::drop(x)
    let r = h.res()
  }
)");

// A handle destructured out of what holds it keeps the borrows after that holder's scope ends.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_handle_destructured_keeps_its_borrows_past_its_source,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor c(a: &Str) -> Gen[&StrView] {
    gen "0"
  }

  fun f() -> Void {
    let x = Str::from("1")
    let mut g: Gen[&StrView]
    {
      let p = (c(&x), 1)
      let (h, n) = p
      g = h
    }
    std::mem::ops::drop(x)
    let r = g.res()
  }
)");

// A handle moved within the frame, with nothing it borrows touched after, is fine.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_handle_moved_by_let, R"(
  cor c(a: &Str) -> Gen[&StrView] {
    gen "0"
  }

  fun f() -> Void {
    let x = Str::from("1")
    let h = c(&x)
    let mut h2 = h
    let r = h2.res()
  }
)");

// A "&mut" a generator yielded points into the generator, which cannot be consumed while it is held.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_generator_consumed_while_its_yielded_mut_borrow_is_held,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor c() -> Gen[&mut S32] {
    let mut n = 0_s32
    gen &mut n
  }

  fun f() -> Void {
    let mut g = c()
    let a = g.res()
    std::mem::ops::drop(g)
    let b = a
  }
)");

// Resuming the generator again ends what it yielded before, as before loans.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_yielded_mut_borrow_used_after_the_next_resume,
  SppUninitializedMemoryUseError, R"(
  cor c() -> Gen[&mut S32] {
    let mut n = 0_s32
    gen &mut n
    gen &mut n
  }

  fun f() -> Void {
    let mut g = c()
    let a = g.res()
    let b = g.res()
    let d = a
  }
)");

// An index or slice borrow given a name is held by it: a second "&mut" of the same value overlaps it (M7.2), when the
// first is used again (M9.2).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_index_borrow_held_by_its_binding,
  SppMemoryOverlapUsageError, R"(
  fun f() -> Void {
    let mut v = std::vector::Vec[S32]::new()
    let a = v[mut 0_uz]
    let b = v[mut 1_uz]
    let z = a@
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_slice_borrow_held_by_its_binding,
  SppMemoryOverlapUsageError, R"(
  fun f() -> Void {
    let mut v = std::vector::Vec[S32]::new()
    let a = v[mut 0_uz to 2_uz]
    let b = v[mut 1_uz]
    let z = a
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_mut_index_borrow_while_a_ref_one_is_held,
  SppMemoryOverlapUsageError, R"(
  fun f() -> Void {
    let mut v = std::vector::Vec[S32]::new()
    let a = v[0_uz]
    let c = v[mut 1_uz]
    let z = a@
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_index_borrow_released_with_its_binding, R"(
  fun f() -> Void {
    let mut v = std::vector::Vec[S32]::new()
    {
      let a = v[mut 0_uz]
    }
    {
      let b = v[mut 1_uz]
    }
  }
)");

// M9.2: a loan lasts to its holder's last use. A conflict with it is an error only if the holder is used again.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_index_borrows_after_the_last_use_of_the_first, R"(
  fun f() -> Void {
    let mut v = std::vector::Vec[S32]::from(&[1, 2])
    let a = v[mut 0_uz]
    a@ = 5
    let b = v[mut 1_uz]
    b@ = 6
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_index_borrow_used_after_a_second_one,
  SppMemoryOverlapUsageError, R"(
  fun f() -> Void {
    let mut v = std::vector::Vec[S32]::from(&[1, 2])
    let a = v[mut 0_uz]
    let b = v[mut 1_uz]
    a@ = 5
    std::mem::ops::drop(v)
  }
)");

// A use earlier in a loop's body is a use after the conflict on the next iteration.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_index_borrow_used_again_round_a_loop,
  SppMemoryOverlapUsageError, R"(
  fun f(b: Bool) -> Void {
    let mut v = std::vector::Vec[S32]::from(&[1, 2])
    {
      let a = v[mut 0_uz]
      loop b {
        a@ = 1
        let c = v[mut 1_uz]
      }
    }
    std::mem::ops::drop(v)
  }
)");

// The shape of "Opt::take_if": the subject is moved after the pattern's borrow of it was last used.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_subject_moved_after_the_last_use_of_a_pattern_borrow, R"(
  fun keep_if(o: Opt[S32]) -> Opt[S32] {
    case o of {
      is Some[S32](&val) {
        case val@ > 0 { ret o }
      }
    }
    ret o
  }
)");

// A generator used after its borrowed value was borrowed again.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_generator_resumed_after_a_conflicting_borrow,
  SppMemoryOverlapUsageError, R"(
  cor co(a: &mut S32) -> Gen[S32] {
    gen 1
  }

  fun write(a: &mut S32) -> Void { }

  fun f() -> Void {
    let mut x = 1_s32
    let mut g = co(&mut x)
    write(&mut x)
    let r = g.res()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_generator_not_resumed_after_a_conflicting_borrow, R"(
  cor co(a: &mut S32) -> Gen[S32] {
    gen 1
  }

  fun write(a: &mut S32) -> Void { }

  fun f() -> Void {
    let mut x = 1_s32
    let mut g = co(&mut x)
    let r = g.res()
    write(&mut x)
  }
)");

// A future may be running while it is held, so its borrow is live to the end of its scope, used again or not.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_borrow_while_a_future_holds_one_whatever_follows,
  SppMemoryOverlapUsageError, R"(
  fun m(a: &mut S32) -> S32 { ret 1 }
  fun read(y: &S32) -> Void { }

  fun f() -> Void {
    let mut x = 1_s32
    let fut = async m(&mut x)
    read(&x)
  }
)");

// A future holds a borrow made through an owner too ("&v[0]"): growing "v" while it is held moves the buffer under it.
// "async k(&v[0])" is lowered into a closure moving in the argument bound to a temporary ("fun |caps $0| k(a=&$0)"),
// whose loan on "v" the future takes.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_owner_mutated_while_a_future_holds_a_borrow_into_it,
  SppMemoryOverlapUsageError, R"(
  fun k(a: &U64) -> U64 { ret 1_u64 }

  fun f() -> Void {
    let mut v = Vec[U64]()
    v.append(42_u64)
    let fut = async k(&v[0_uz])
    v.append(9_u64)
    let r = fut.await
  }
)");

// A closure returning a generator over what it borrows hands that borrow out of the call, as "ret walk(&s)" would
// (E2): "s" could be dropped while the generator lives, which read freed memory.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_closure_returns_a_generator_over_its_borrowed_capture,
  SppSecondClassBorrowViolationError, R"(
  cor walk(s: &Str) -> Gen[Str] {
    gen s.clone()
  }

  fun f() -> Void {
    let s: Str = Str::from("abc")
    let c = |caps &s| walk(&s)
    let g = c()
    std::mem::ops::drop(s)
    loop x in g { }
  }
)");

// A holder given to a call hands it the ways to what it borrows: two ways to one place in one call, at once.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_closure_borrowed_beside_what_it_captures,
  SppMemoryOverlapUsageError, R"(
  fun take[F](c: &F, y: &mut S32) -> Void { }

  fun f() -> Void {
    let mut x = 1_s32
    let mut c = |caps &mut x| { x@ = 2_s32 }
    take(&c, &mut x)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_skip_inside_an_index, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let mut w = D(n=1)
    let mut z = D(n=2)
    let mut i = 0
    let v = Vec[S32]::from(&[1, 2])
    loop i < 2 {
      i += 1
      let x = v[case i == 1 { skip } else { 1_uz }]@
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_owner_used_after_an_exit_inside_an_index, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let mut w = D(n=1)
    let mut z = D(n=2)
    let mut i = 0
    let v = Vec[S32]::from(&[1, 2])
    loop true {
      let x = v[case i == 0 { exit } else { 1_uz }]@
    }
    let q = v
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_skip_inside_the_call_a_let_holds, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let mut w = D(n=1)
    let mut z = D(n=2)
    let mut i = 0
    loop i < 2 {
      i += 1
      let mut g = items(&mut w, case i == 1 { skip } else { 1 })
      let x = g.res()
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_skip_inside_the_value_an_exit_gives, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let mut w = D(n=1)
    let mut z = D(n=2)
    let mut i = 0
    let mut g = loop true {
      i += 1
      exit items(&mut w, case i == 1 { skip } else { 1 })
    }
    let y = g.res()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_replaced_by_another_borrow_of_the_same, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let mut w = D(n=1)
    let mut z = D(n=2)
    let mut i = 0
    let mut g = items(&mut w, 0)
    g = items(&mut w, 1)
    let y = g.res()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_tuple_replaced_by_another_borrow_of_the_same, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let mut w = D(n=1)
    let mut z = D(n=2)
    let mut i = 0
    let mut g = (items(&mut w, 0), 1)
    g = (items(&mut w, 1), 2)
    let y = g.0.res()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemLoans,
  test_valid_two_replaced_by_each_others_borrows, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let mut w = D(n=1)
    let mut z = D(n=2)
    let mut i = 0
    let mut g = items(&mut w, 0)
    let mut h = items(&mut z, 0)
    g, h = items(&mut z, 0), items(&mut w, 0)
    let y = g.res()
    let x = h.res()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_old_borrow_kept_by_an_exit_inside_the_new_value, SppMemoryOverlapUsageError, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let mut w = D(n=1)
    let mut z = D(n=2)
    let mut i = 0
    let mut g = items(&mut w, 0)
    loop true { g = items(&mut z, case i == 0 { exit } else { 1 }) }
    eat(w)
    let y = g.res()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_borrow_given_by_an_exit_before_the_loops_end, SppMovingEscapingBorrowedMemoryError, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let mut w = D(n=1)
    let mut z = D(n=2)
    let mut i = 0
    let mut g = loop true {
      case i == 0 { exit items(&mut w, 0) }
      i += 1
    }
    eat(w)
    let y = g.res()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_borrow_passed_through_a_call_to_its_own_holder, SppMovingEscapingBorrowedMemoryError, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let mut w = D(n=1)
    let mut z = D(n=2)
    let mut i = 0
    let mut g = items(&mut w, 0)
    g = id(g)
    eat(w)
    let y = g.res()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_owner_moved_later_in_the_same_tuple, SppMovingEscapingBorrowedMemoryError, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let mut w = D(n=1)
    let mut z = D(n=2)
    let mut i = 0
    let t = (items(&mut w, 0), eat(w))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_copied_closures_original_used, SppMovingEscapingBorrowedMemoryError, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let u = D(n=1)
    let c = |k: S32 caps &u| u.n + k
    let d = c
    eat(u)
    let y = c(1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_closure_in_a_tuple_made_in_a_block, SppMovingEscapingBorrowedMemoryError, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let u = D(n=1)
    let c = |k: S32 caps &u| u.n + k
    let t = {
      let k = 1
      (c, k)
    }
    eat(u)
    let y = t.0(1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_closure_in_a_tuple_made_in_a_branch, SppMovingEscapingBorrowedMemoryError, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f(b: Bool) -> Void {
    let u = D(n=1)
    let c = |k: S32 caps &u| u.n + k
    let t = case b { (c, 1) } else { (c, 2) }
    eat(u)
    let y = t.0(1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemLoans,
  test_invalid_borrow_given_by_an_exit_through_nested_loops, SppMovingEscapingBorrowedMemoryError, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> Void { }
  fun id[T](t: T) -> T { ret t }
  cor items(d: &mut D, k: S32) -> Gen[S32] {
    gen d.n
    gen d.n
  }
  fun f() -> Void {
    let mut w = D(n=1)
    let mut z = D(n=2)
    let mut i = 0
    let mut g = loop true {
      exit loop true { exit loop true { exit loop true { exit items(&mut w, 0) } } }
    }
    eat(w)
    let y = g.res()
  }
)");

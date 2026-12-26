#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemoryEscapingBorrows,
  test_invalid_memory_escaping_borrows_conflicting_borrow_mut_mut,
  SppMemoryOverlapUsageError, R"(
  cor c(a: &mut Str) -> Gen[&StrView] {
    gen "0"
  }

  fun f() -> Void {
    let mut x = Str::from("123")
    let coro1 = c(&mut x)
    let coro2 = c(&mut x)
    std::hints::black_box(&coro1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemoryEscapingBorrows,
  test_invalid_memory_escaping_borrows_conflicting_borrow_mut_ref,
  SppMemoryOverlapUsageError, R"(
  cor c1(a: &mut Str) -> Gen[&StrView] {
    gen "0"
  }

  cor c2(a: &Str) -> Gen[&StrView] {
    gen "1"
  }

  fun f() -> Void {
    let mut x = Str::from("123")
    let coro1 = c1(&mut x)
    let coro2 = c2(&x)
    std::hints::black_box(&coro1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMemoryEscapingBorrows,
  test_invalid_memory_escaping_borrows_conflicting_borrow_ref_mut,
  SppMemoryOverlapUsageError, R"(
  cor c1(a: &Str) -> Gen[&StrView] {
    gen "0"
  }

  cor c2(a: &mut Str) -> Gen[&StrView] {
    gen "1"
  }

  fun f() -> Void {
    let mut x = Str::from("123")
    let coro1 = c1(&x)
    let coro2 = c2(&mut x)
    std::hints::black_box(&coro1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMemoryEscapingBorrows,
  test_valid_memory_escaping_borrows_conflicting_borrow_ref_ref, R"(
  cor c(a: &Str) -> Gen[&StrView] {
    gen "0"
  }

  fun f() -> Void {
    let mut x = Str::from("123")
    {
      let coro1 = c(&x)
      let coro2 = c(&x)
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_moving_pinned_borrow_let,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor g(a: &Str) -> Gen[Str, Bool] { }

  fun f() -> Void {
    let x = Str::from("hello world")
    let coroutine = g(&x)
    let y = x
    std::hints::black_box(&coroutine)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_moving_pinned_borrow_assign_variable,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor g(a: &Str) -> Gen[Str, Bool] { }

  fun f() -> Void {
    let y: Str
    let x = Str::from("hello world")
    let coroutine = g(&x)
    y = x
    std::hints::black_box(&coroutine)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_moving_pinned_borrow_assign_attribute,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor g(a: &Str) -> Gen[Str, Bool] { }

  cls A {
    !public a: Str
  }

  fun f(mut a: A) -> Void {
    let y: Str
    let x = Str::from("hello world")
    let coroutine = g(&x)
    std::mem::ops::drop(a.a)
    a.a = x
    std::hints::black_box(&coroutine)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_moving_pinned_borrow_func_call,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor g(a: &Str) -> Gen[Str, Bool] { }

  fun f(x: Str) -> Void { }

  fun h() -> Void {
    let x = Str::from("hello world")
    let coroutine = g(&x)
    f(x)
    std::hints::black_box(&coroutine)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_moving_pinned_borrow_object_init,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor g(a: &Str) -> Gen[Str, Bool] { }

  cls A {
    !public a: Str
  }

  fun h() -> Void {
    let x = Str::from("hello world")
    let coroutine = g(&x)
    let a = A(a=x)
    std::hints::black_box(&coroutine)
  }
)");

// The generator holding the borrow ends where the value leaves its scope, so it is never used after the move (M9.2).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstEscapingBorrows,
  test_valid_memory_moving_borrowed_value_as_its_holder_ends_inner_scope_return, R"(
  cor g(a: &Str) -> Gen[Str, Bool] { }

  fun h() -> Void {
    let y = {
      let x = Str::from("hello world")
      let coroutine = g(&x)
      std::mem::ops::drop(coroutine)
      x
    }
  }
)");

// The generator holding the borrow ends where the value leaves its scope, so it is never used after the move (M9.2).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstEscapingBorrows,
  test_valid_memory_moving_borrowed_value_as_its_holder_ends_loop_escape, R"(
  cor g(a: &Str) -> Gen[Str, Bool] { }

  fun h() -> Void {
    let looped = loop true {
      let x = Str::from("hello world")
      let coroutine = g(&x)
      exit x
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_moving_pinned_borrow_gen,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor g(a: &Str) -> Gen[Str, Bool] { }

  cor h() -> Gen[Str, Bool] {
    let x = Str::from("hello world")
    let coroutine = g(&x)
    let sent = gen x
    std::hints::black_box(&coroutine)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_moving_pinned_borrow_ret,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor g(a: &Str) -> Gen[Str, Bool] { }

  fun h() -> Gen[Str, Bool] {
    let x = Str::from("hello world")
    let coroutine = g(&x)
    ret coroutine
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstEscapingBorrows,
  test_valid_memory_move_value_not_pinned, R"(
  cor g(a: &Str) -> Gen[Str, Bool] { }

  fun f() -> Void {
    let x = Str::from("hello world")
    let y = Str::from("other")
    {
      let coroutine = g(&x)
      let z = y
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstEscapingBorrows,
  test_valid_memory_move_after_pinned_borrow_scope_released, R"(
  cor g(a: &Str) -> Gen[Str, Bool] { }

  fun f() -> Void {
    let x = Str::from("hello world")
    {
      let coroutine = g(&x)
    }
    let y = x
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_move_after_pinned_borrow_held_by_outer_handle,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor g(a: &Str) -> Gen[Str, Bool] { }

  fun f() -> Void {
    let x = Str::from("hello world")
    let coroutine: Gen[Str, Bool]
    {
      coroutine = g(&x)
    }
    let y = x
    std::hints::black_box(&coroutine)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstEscapingBorrows,
  test_valid_memory_deref_of_indexed_element_holds_no_escaping_borrow, R"(
  fun f() -> Void {
    let mut xs = Vec[U32]()
    xs.append(1_u32)
    let a = xs[0_uz]@
    let b = xs
  }
)");

// Moving a value an iterator or future borrows is caught, but assigning over it is not.
// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_assign_over_iterated_vector,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun f() -> Void {
    let mut v = Vec[S32]()
    loop x in v.iter_ref() {
      v = Vec[S32]()
    }
    std::mem::ops::drop(v)
  }
)");

// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_assign_while_borrowed_by_a_future,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun g(a: &mut S32) -> S32 { ret 1 }

  fun f() -> Void {
    let mut v = 1
    let x = async g(&mut v)
    v = 5
    let r = x.await
  }
)");

// Borrowing a value a future holds "&mut" was caught, but copying it out was not.
// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_read_while_mutably_borrowed_by_a_future,
  SppMemoryOverlapUsageError, R"(
  fun g(a: &mut S32) -> S32 { ret 1 }

  fun f() -> Void {
    let mut v = 1
    let x = async g(&mut v)
    let y = v
    let r = x.await
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstEscapingBorrows,
  test_valid_memory_read_while_immutably_borrowed_by_a_future, R"(
  fun g(a: &S32) -> S32 { ret 1 }

  fun f() -> Void {
    let v = 1
    let x = async g(&v)
    let y = v
    let r = x.await
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_mut_borrow_beside_an_unnamed_generator_borrowing_it,
  SppMemoryOverlapUsageError, R"(
  cor g(a: &mut U64) -> Gen[U64] { }

  fun h(a: &mut U64, b: Gen[U64]) -> Void { }

  fun f() -> Void {
    let mut x = 0_u64
    h(&mut x, g(&mut x))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_mut_borrow_after_an_unnamed_generator_borrowing_it,
  SppMemoryOverlapUsageError, R"(
  cor g(a: &mut U64) -> Gen[U64] { }

  fun h(b: Gen[U64], a: &mut U64) -> Void { }

  fun f() -> Void {
    let mut x = 0_u64
    h(g(&mut x), &mut x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_mut_borrow_beside_an_unnamed_generator_ref_borrowing_it,
  SppMemoryOverlapUsageError, R"(
  cor g(a: &U64) -> Gen[U64] { }

  fun h(a: &mut U64, b: Gen[U64]) -> Void { }

  fun f() -> Void {
    let mut x = 0_u64
    h(&mut x, g(&x))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_mut_borrow_beside_an_unnamed_future_borrowing_it,
  SppMemoryOverlapUsageError, R"(
  fun g(a: &mut U64) -> U64 { ret 1_u64 }

  fun h[T](a: &mut U64, b: T) -> Void { }

  fun f() -> Void {
    let mut x = 0_u64
    h(&mut x, async g(&mut x))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_mut_borrow_while_a_generator_passed_through_a_call_borrows_it,
  SppMemoryOverlapUsageError, R"(
  cor g(a: &mut U64) -> Gen[U64] { }

  fun id[T](t: T) -> T { ret t }

  fun h(a: &mut U64, b: &mut Gen[U64]) -> Void { }

  fun f() -> Void {
    let mut x = 0_u64
    let mut c = id(g(&mut x))
    h(&mut x, &mut c)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_mut_borrow_beside_an_unnamed_generator_passed_through_a_call,
  SppMemoryOverlapUsageError, R"(
  cor g(a: &mut U64) -> Gen[U64] { }

  fun id[T](t: T) -> T { ret t }

  fun h(a: &mut U64, b: Gen[U64]) -> Void { }

  fun f() -> Void {
    let mut x = 0_u64
    h(&mut x, id(g(&mut x)))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstEscapingBorrows,
  test_valid_memory_mut_borrow_beside_an_unnamed_generator_borrowing_another_place, R"(
  cor g(a: &mut U64) -> Gen[U64] { }

  fun h(a: &mut U64, b: Gen[U64]) -> Void { }

  fun f() -> Void {
    let mut x = 0_u64
    let mut y = 0_u64
    h(&mut x, g(&mut y))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstEscapingBorrows,
  test_valid_memory_mut_borrow_after_an_unnamed_generator_is_consumed_into_a_value, R"(
  cor g(a: &mut U64) -> Gen[U64] { }

  fun count(b: Gen[U64]) -> U64 { ret 0_u64 }

  fun h(a: &mut U64) -> Void { }

  fun f() -> Void {
    let mut x = 0_u64
    let n = count(g(&mut x))
    h(&mut x)
    std::hints::black_box(&n)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstEscapingBorrows,
  test_valid_memory_mut_borrow_after_an_unnamed_generator_statement_ends, R"(
  cor g(a: &mut U64) -> Gen[U64] { }

  fun id[T](t: T) -> T { ret t }

  fun h(a: &mut U64) -> Void { }

  fun f() -> Void {
    let mut x = 0_u64
    id(g(&mut x))
    h(&mut x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_mut_borrow_beside_an_unnamed_generator_method_borrowing_it,
  SppMemoryOverlapUsageError, R"(
  cls A { }

  sup A {
    !public cor items(&mut self) -> Gen[U64] { }
  }

  fun h(a: &mut A, b: Gen[U64]) -> Void { }

  fun f() -> Void {
    let mut a = A()
    h(&mut a, a.items())
  }
)");

// A method call on an unnamed generator borrows the generator, which is reached through what it pins: the receiver's
// borrow holds those pins, rather than the call holding them apart (they overlapped: E20 on "a.items().res()").
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstEscapingBorrows,
  test_valid_memory_resume_of_an_unnamed_generator_method_borrowing_mutably, R"(
  cls A { }

  sup A {
    !public cor items(&mut self) -> Gen[U64] { gen 1_u64 }
  }

  fun f() -> Void {
    let mut a = A()
    let r = a.items().res()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstEscapingBorrows,
  test_valid_memory_resume_of_an_unnamed_generator_method_borrowing_immutably, R"(
  cls A { }

  sup A {
    !public cor items(&self) -> Gen[U64] { gen 1_u64 }
  }

  fun f() -> Void {
    let a = A()
    let r = a.items().res()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstEscapingBorrows,
  test_valid_memory_borrow_of_an_unnamed_generator_method, R"(
  cls A { }

  sup A {
    !public cor items(&mut self) -> Gen[U64] { gen 1_u64 }
  }

  fun peek(g: &Gen[U64]) -> Void { }

  fun f() -> Void {
    let mut a = A()
    peek(&a.items())
  }
)");

// Held by the borrow of the generator, a "&mut" pin makes that borrow exclusive: beside "&a" it still overlaps.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_ref_borrow_beside_a_borrowed_unnamed_generator_method_borrowing_mutably,
  SppMemoryOverlapUsageError, R"(
  cls A { }

  sup A {
    !public cor items(&mut self) -> Gen[U64] { gen 1_u64 }
  }

  fun h(a: &A, g: &Gen[U64]) -> Void { }

  fun f() -> Void {
    let mut a = A()
    h(&a, &a.items())
  }
)");

// A borrowed generator that is no place (a free call's) holds its pins through the call, as before.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstEscapingBorrows,
  test_invalid_memory_mut_borrow_beside_a_borrowed_unnamed_generator_borrowing_it,
  SppMemoryOverlapUsageError, R"(
  cor g(x: &mut U64) -> Gen[U64] { gen 1_u64 }

  fun h(x: &mut U64, c: &mut Gen[U64]) -> Void { }

  fun f() -> Void {
    let mut x = 1_u64
    h(&mut x, &mut g(&mut x))
  }
)");

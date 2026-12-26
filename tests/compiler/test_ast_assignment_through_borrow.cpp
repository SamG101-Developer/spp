#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_valid_assign_through_a_mutable_borrow_parameter, R"(
  fun g(x: &mut S32) -> Void {
    x@ = 5
  }

  fun f() -> Void {
    let mut n = 0
    g(&mut n)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_valid_compound_assign_through_a_mutable_borrow_parameter, R"(
  fun g(x: &mut S32) -> Void {
    x@ += 1
  }

  fun f() -> Void {
    let mut n = 0
    g(&mut n)
    g(&mut n)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_valid_every_compound_operator_through_a_borrow, R"(
  fun g(x: &mut S32) -> Void {
    x@ += 1
    x@ -= 1
    x@ *= 2
    x@ /= 2
    x@ %= 3
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_valid_read_through_a_shared_borrow, R"(
  fun g(x: &S32) -> S32 {
    ret x@ + 1
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_valid_write_through_a_borrow_bound_by_a_case_pattern, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f() -> Void {
    let mut p = Point(x=1, y=2)
    case p is Point(&mut x, ..) { x@ += 1 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_valid_write_through_a_yielded_mutable_borrow, R"(
  cls Holder { !public v: S32 }

  sup Holder {
    !public cor get_mut(&mut self) -> std::generator::GenOnce[&mut S32] {
      gen &mut self.v
    }
  }

  fun f() -> Void {
    let mut h = Holder(v=1)
    h.get_mut()@ += 1
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_valid_write_through_a_nested_field_borrow, R"(
  cls Inner { !public v: S32 }
  cls Outer { !public inner: Inner }

  fun g(x: &mut S32) -> Void {
    x@ = 9
  }

  fun f() -> Void {
    let mut o = Outer(inner=Inner(v=1))
    g(&mut o.inner.v)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_invalid_write_through_a_shared_borrow,
  SppInvalidMutationError, R"(
  fun g(x: &S32) -> Void {
    x@ = 5
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_invalid_mutable_borrow_of_an_immutable_symbol,
  SppInvalidMutationError, R"(
  fun g(x: &mut S32) -> Void { }

  fun f() -> Void {
    let n = 0
    g(&mut n)
  }
)");

// What a write goes through is checked as it is anywhere else: it was not, so each of these compiled, and the moves
// were double frees.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_invalid_write_through_an_index_of_an_immutable,
  SppInvalidMutationError, R"(
  fun f() -> Void {
    let v = Vec[S32]::from(&[1, 2])
    v[mut 0_uz]@ = 3
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_invalid_write_through_a_call_on_an_immutable,
  SppInvalidMutationError, R"(
  fun f() -> Void {
    let v = Vec[S32]::from(&[1, 2])
    v.index_mut(0_uz)@ = 3
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_invalid_write_through_an_index_of_a_moved_value,
  SppUninitializedMemoryUseError, R"(
  fun f() -> Void {
    let mut v = Vec[S32]::from(&[1, 2])
    std::mem::ops::drop(v)
    v[mut 0_uz]@ = 3
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_invalid_use_of_what_a_written_index_moved,
  SppUninitializedMemoryUseError, R"(
  fun take(v: Vec[S32]) -> USize { ret 0_uz }

  fun f() -> Void {
    let mut v = Vec[S32]::from(&[1, 2])
    let w = Vec[S32]::from(&[1])
    v[mut take(w)]@ = 3
    let n = w.len()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_invalid_attribute_write_through_an_index_of_an_immutable,
  SppInvalidMutationError, R"(
  cls P { !public a: S32 }

  fun f() -> Void {
    let v = Vec[P]::new()
    v[mut 0_uz].a = 3
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_invalid_attribute_write_through_an_immutable_index,
  SppInvalidMutationError, R"(
  cls P { !public a: S32 }

  fun f() -> Void {
    let mut v = Vec[P]::new()
    v[0_uz].a = 3
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_invalid_attribute_write_through_an_index_of_a_moved_value,
  SppUninitializedMemoryUseError, R"(
  cls P { !public a: S32 }

  fun f() -> Void {
    let mut v = Vec[P]::new()
    std::mem::ops::drop(v)
    v[mut 0_uz].a = 3
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_invalid_move_in_a_loop_by_a_written_index,
  SppInconsistentlyInitializedMemoryUseError, R"(
  fun take(v: Vec[S32]) -> USize { ret 0_uz }

  fun f(a: Bool) -> Void {
    let mut v = Vec[S32]::from(&[1, 2])
    let w = Vec[S32]::from(&[1])
    loop a { v[mut take(w)]@ = 3 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AssignmentThroughBorrowAst,
  test_valid_writes_through_computed_borrows, R"(
  cls P { !public a: S32 }

  fun f(v: &mut Vec[P], n: &mut Vec[S32], i: &Vec[USize]) -> Void {
    v[mut 0_uz].a = 3
    v[mut 0_uz]@ = P(a=4)
    n[mut i[0_uz]@]@ = n[0_uz]@ + 4
    n[mut 0_uz]@, n[mut 1_uz]@ = n[1_uz]@, n[0_uz]@
    n.index_mut(0_uz)@ += 1
  }
)");

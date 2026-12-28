#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_indexing_non_indexable_type,
  SppMemberAccessNonIndexableError, R"(
  cls Point {
    x: S32
    y: S32
  }

  fun f(p: Point) -> Void {
    p.0
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_tuple_index_out_of_bounds,
  SppMemberAccessOutOfBoundsError, R"(
  fun f(p: (S32, S32)) -> Void {
    p.2
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_tuple_index_past_every_size,
  SppMemberAccessOutOfBoundsError, R"(
  fun f(p: (S32, S32)) -> Void {
    p.99999999999999999999
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_tuple_index_type_mismatch,
  SppTypeMismatchError, R"(
  fun f(p: (S32, Str)) -> Void {
    let mut x = p.0
    x = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_tuple_index, R"(
  fun f(p: (S32, S32)) -> Void {
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_tuple_index_type_match, R"(
  fun f(p: (S32, Str)) -> Void {
    let mut x = p.0
    x = 123
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_array_index_out_of_bounds,
  SppMemberAccessOutOfBoundsError, R"(
  fun f(p: [Bool; 2_uz]) -> Void {
    p.2
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_array_index_type_mismatch,
  SppTypeMismatchError, R"(
  fun f(p: [Bool; 2_uz]) -> Void {
    let mut x = p.0
    x = 123
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_array_index, R"(
  fun f(p: [Bool; 2_uz]) -> Void {
    let mut x = p.0
    x = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_array_index_type_check, R"(
  fun f(p: [Bool; 2_uz]) -> Void {
    let mut x = p.0
    x = false
  }
)");

// Chained indices are one access each: "p.1.2.3" is "((p.1).2).3", never an
// access by the decimal "1.2".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_nested_tuple_index, R"(
  fun f(p: (Bool, (S32, Bool))) -> Void {
    let mut x = p.1.0
    x = 123
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_nested_tuple_index_three_levels, R"(
  fun f(p: (Bool, (Bool, Bool, (Bool, Bool, Bool, S32)))) -> Void {
    let mut x = p.1.2.3
    x = 123
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_nested_tuple_index_type_mismatch,
  SppTypeMismatchError, R"(
  fun f(p: (Bool, (Bool, Bool, (Bool, Bool, Bool, S32)))) -> Void {
    let mut x = p.1.2.3
    x = false
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_nested_tuple_inner_index_out_of_bounds,
  SppMemberAccessOutOfBoundsError, R"(
  fun f(p: (S32, S32, (S32, S32))) -> Void {
    p.2.2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_nested_array_index, R"(
  fun f(p: [[Bool; 2_uz]; 3_uz]) -> Void {
    let mut x = p.2.1
    x = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_nested_array_index_three_levels, R"(
  fun f(p: [[[Bool; 4_uz]; 3_uz]; 2_uz]) -> Void {
    let mut x = p.1.2.3
    x = false
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_nested_array_index_type_mismatch,
  SppTypeMismatchError, R"(
  fun f(p: [[[Bool; 4_uz]; 3_uz]; 2_uz]) -> Void {
    let mut x = p.1.2.3
    x = 123
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_nested_array_inner_index_out_of_bounds,
  SppMemberAccessOutOfBoundsError, R"(
  fun f(p: [[Bool; 2_uz]; 3_uz]) -> Void {
    p.2.2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_index_of_array_in_tuple, R"(
  fun f(p: (S32, [Bool; 3_uz])) -> Void {
    let mut x = p.1.2
    x = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_index_of_tuple_in_array, R"(
  fun f(p: [(Bool, S32); 3_uz]) -> Void {
    let mut x = p.2.1
    x = 123
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_generic_type_indexing,
  SppMemberAccessNonIndexableError, R"(
  fun f[T](p: T) -> Void {
    p.0
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_generic_type_member_access,
  SppIdentifierUnknownError, R"(
  fun f[T](p: T) -> Void {
    p.x
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_field_on_variable,
  SppIdentifierUnknownError, R"(
  fun f(p: S32) -> Void {
    p.x
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_field_on_variable, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f(p: Point) -> Void {
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_field_type_match, R"(
  cls Point {
    !public x: Str
    !public y: S32
  }

  fun f(p: Point) -> Void {
    let mut x = p.x
    std::mem::ops::drop(x)
    x = Str::from("hello world")
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_field_type_mismatch,
  SppTypeMismatchError, R"(
  cls Point {
    !public x: Str
    !public y: S32
  }

  fun f(p: Point) -> Void {
    let mut x = p.x
    x = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_field_copy_on_borrowed_variable, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f(p: &Point) -> Void {
    let y = p.x
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_nested_field_access, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  cls Line {
    !public start: Point
    !public end: Point
  }

  fun f(l: Line) -> Void {
    let mut x = l.start.x
    x = 123
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_forwarded_member_access, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f(p: std::rc::rc::Rc[Point]) -> Void {
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_runtime_operator_application_on_namespace,
  SppMemberAccessStaticOperatorExpectedError, R"(
  fun f() -> Void {
    std.print()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_runtime_operator_application_on_type,
  SppMemberAccessStaticOperatorExpectedError, R"(
  cls Point {
    x: S32
    y: S32
  }

  sup Point {
    fun f() -> Void { }
  }

  fun f() -> Void {
    Point.f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_attribute_read_through_a_value_over_a_constant_of_one_name, R"(
  cls Point {
    !public x: U32
  }

  sup Point {
    !public cmp x: Bool = true
  }

  fun f() -> Void {
    let p = Point(x=1_u32)
    let a: U32 = p.x
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_constant_read_through_a_value,
  SppMemberAccessStaticOperatorExpectedError, R"(
  cls Point { }

  sup Point {
    !public cmp x: Bool = true
  }

  fun f() -> Void {
    let p = Point()
    let a = p.x
    drop(p)
  }
)");

// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_valid_tuple_element_through_a_borrow, R"(
  fun f(t: &Tup[S32, S32]) -> S32 {
    ret t.0
  }
)");

// The left side's type is spelled in the error: a call's is a fresh one, held until the error is built ("ERR_ARGS").
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_index_into_a_call_result_that_is_no_tuple,
  SppMemberAccessNonIndexableError, R"(
  fun mk() -> S32 { ret 1 }

  fun f() -> Void {
    let x = mk().0
  }
)");

// A namespace may name only the left of a member access itself, not something inside it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorRuntimeMemberAccessAst,
  test_invalid_namespace_as_an_argument_inside_a_member_access,
  SppIdentifierUnknownError, R"(
  fun foo(x: S32) -> S32 { ret x }

  fun f() -> Void {
    let y = foo(std).x
  }
)");

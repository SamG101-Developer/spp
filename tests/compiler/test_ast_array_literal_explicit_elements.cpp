#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_invalid_element_ast,
  SppInvalidPrimaryExpressionError, R"(
  fun f() -> Void {
    let a = [Bool]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_invalid_different_element_types,
  SppTypeMismatchError, R"(
  fun f() -> Void {
    let a = [1, false, 3]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_invalid_different_element_types_by_generic,
  SppTypeMismatchError, R"(
  fun f() -> Void {
    let a = [[1], [2, 3]]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_invalid_immutably_borrowed_elements,
  SppSecondClassBorrowViolationError, R"(
  fun f(a: &Str) -> Void {
    let b = [a]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_invalid_mutably_borrowed_elements,
  SppSecondClassBorrowViolationError, R"(
  fun f(a: &mut Str) -> Void {
    let b = [a]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_valid_1_element, R"(
  fun f() -> Void {
    let a = [1]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_valid_n_elements, R"(
  fun f() -> Void {
    let a = [1, 2, 3]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_valid_nested_array_elements, R"(
  fun f() -> Void {
    let a = [[1, 2], [3, 4]]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_valid_nested_tuple_elements, R"(
  fun f() -> Void {
    let a = [(1, 2), (3, 4)]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_valid_array_literal_argument_consumes_its_elements, R"(
  fun f(p: Str, q: Str) -> Void {
    drop([p, q])
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_invalid_use_of_an_element_moved_into_an_array_literal_argument,
  SppUninitializedMemoryUseError, R"(
  fun f(p: Str, q: Str) -> Void {
    drop([p, q])
    drop(p)
  }
)");

// A "case" giving a value as an element takes the element's type, not the array's (open-bugs #61).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_valid_case_expression_as_first_element_of_a_let, R"(
  fun f(c: Bool) -> Void {
    let a = [case c { 1_u8 } else { 2_u8 }, 3_u8]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_valid_case_expression_as_first_element_of_a_return, R"(
  fun f(c: Bool) -> Arr[U8, 2_uz] {
    ret [case c { 1_u8 } else { 2_u8 }, 3_u8]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_valid_case_expression_as_last_element, R"(
  fun f(c: Bool) -> Arr[U8, 2_uz] {
    ret [3_u8, case c { 1_u8 } else { 2_u8 }]
  }
)");

// "Void" is a zero-sized type: an array of them is laid out with no storage, its length intact.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_valid_void_element, R"(
  fun v() -> Void { }
  fun f() -> Void {
    let a = [v(), v()]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_valid_void_element_through_an_inferred_generic, R"(
  fun v() -> Void { }
  fun f[T](x: T) -> Void { let a = [x] }
  fun g() -> Void { f(v()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_valid_element_moves_what_an_earlier_one_read, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> S32 { ret d.n }
  fun id(n: S32) -> S32 { ret n }
  fun f(d: D) -> Arr[S32, 2_uz] { ret [d.n, eat(d)] }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_invalid_element_reads_what_an_earlier_one_moved,
  SppUninitializedMemoryUseError, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> S32 { ret d.n }
  fun id(n: S32) -> S32 { ret n }
  fun f(d: D) -> Arr[D, 2_uz] { ret [d, D(n=d.n)] }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralExplicitElementsAst,
  test_invalid_use_of_what_a_borrowed_literal_moved,
  SppUninitializedMemoryUseError, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> S32 { ret d.n }
  fun id(n: S32) -> S32 { ret n }
  fun look(t: &Arr[D, 1_uz]) -> Void { }
  fun f(d: D) -> S32 {
    look(&[d])
    ret d.n
  }
)");

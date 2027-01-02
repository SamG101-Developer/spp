#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_element_ast,
  SppInvalidPrimaryExpressionError, R"(
  fun f() -> Void {
    let a = [Bool; 1_uz]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_immutably_borrowed_element,
  SppSecondClassBorrowViolationError, R"(
  fun f(a: &Bool) -> Void {
    let b = [a; 1_uz]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_mutably_borrowed_element,
  SppSecondClassBorrowViolationError, R"(
  fun f(a: &mut Bool) -> Void {
    let b = [a; 1_uz]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_non_copyable_element,
  SppNonCopyableTypeError, R"(
  fun f() -> Void {
    let a = [Str::from("hello"); 1_uz]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_non_constant_size,
  SppCompTimeConstantError, R"(
  fun f() -> Void {
    let b = 100_u32
    let a = [1_u32; b]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_non_constant_size_in_template,
  SppCompTimeConstantError, R"(
  fun g[cmp n: USize]() -> Void {
    let b = 100_uz
    let a = [1_u32; b]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_loop_variable_size_with_comp_generic_in_template,
  SppCompTimeConstantError, R"(
  fun g[cmp n: USize]() -> Void {
    loop i in std::range::Range::between(0_uz, n) {
      let a = [1_u32; n - i]
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_size_ast,
  SppInvalidPrimaryExpressionError, R"(
  fun f() -> Void {
    let a = [1_u32; Bool]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_size_type,
  SppTypeMismatchError, R"(
  fun f() -> Void {
    let a = [false; 1]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_size_literal, R"(
  fun f() -> Void {
    let a = [false; 1_uz]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_size_constant, R"(
  fun f[cmp n: USize]() -> Void {
    let a = [false; n]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_size_constant_expression, R"(
  fun f[cmp n: USize]() -> Void {
    let mut a = [false; 1_uz + 2_uz]
    a = [false, false, false]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_size_case_expression, R"(
  fun f() -> Void {
    let a = [false; case true { 2_uz } else { 3_uz }]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_size_case_expression_then_scoped_code, R"(
  fun f(p: Str) -> Void {
    let a = [false; case true { 2_uz } else { 3_uz }]
    case true {
      let q = p
    }
    else {
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_move_after_size_case_expression,
  SppUninitializedMemoryUseError, R"(
  fun f(p: Str) -> Void {
    let a = [false; case true { 2_uz } else { 3_uz }]
    case true {
      drop(p)
      drop(p)
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_array_used_after_size_case_expression_and_scoped_code, R"(
  fun f() -> Void {
    let a = [1_s32; case true { 2_uz } else { 3_uz }]
    case true {
      let s = "hello"
    }
    let b = a
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_size_comp_generic_instantiated, R"(
  fun f[cmp n: USize]() -> Void {
    let a = [false; n]
  }

  fun g() -> Void {
    f[4_uz]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_size_comp_generic_expression_instantiated, R"(
  fun f[cmp n: USize]() -> Void {
    let a = [false; n + 1_uz]
    let b: Arr[Bool, n + 1_uz] = a
  }

  fun g() -> Void {
    f[4_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_size_comp_generic_expression_mismatch,
  SppTypeMismatchError, R"(
  fun f[cmp n: USize]() -> Void {
    let a = [false; n + 1_uz]
    let b: Arr[Bool, n] = a
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_size_comp_generic_returned, R"(
  fun f[cmp n: USize]() -> Arr[Bool, n] {
    ret [false; n]
  }

  fun g() -> Void {
    let a: Arr[Bool, 3_uz] = f[3_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_size_comp_generic_returned_mismatch,
  SppTypeMismatchError, R"(
  fun f[cmp n: USize]() -> Arr[Bool, n] {
    ret [false; n]
  }

  fun g() -> Void {
    let a: Arr[Bool, 4_uz] = f[3_uz]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_size_case_expression_on_comp_generic_instantiated, R"(
  fun f[cmp n: USize]() -> Void {
    let a = [false; case n == 1_uz { 2_uz } else { n }]
    let b = a
  }

  fun g() -> Void {
    f[4_uz]()
    f[1_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_size_case_expression_on_comp_generic_against_a_concrete_type,
  SppTypeMismatchError, R"(
  fun f[cmp n: USize]() -> Void {
    let a = [false; case n == 1_uz { 2_uz } else { n }]
    let b: Arr[Bool, 2_uz] = a
  }

  fun g() -> Void {
    f[4_uz]()
  }
)");

// The size is memory checked as any expression is.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_size_reading_an_uninitialized_variable,
  SppUninitializedMemoryUseError, R"(
  fun f[cmp n: USize]() -> Void {
    let a = [false; case n == 1_uz { let m: USize
      m } else { n }]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_repeated_element_as_a_receiver, R"(
  fun f() -> USize {
    ret [1_u64; 1_uz + 1_uz].len()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_case_size_against_an_annotated_let, R"(
  fun f() -> Void {
    let a: [S32; 3_uz] = [1; case true { 3_uz } else { 4_uz }]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_case_size_against_a_return_type, R"(
  fun f() -> [S32; 4_uz] {
    ret [1; case false { 3_uz } else { 4_uz }]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_invalid_case_size_mismatching_an_annotated_let,
  SppTypeMismatchError, R"(
  fun f() -> Void {
    let a: [S32; 4_uz] = [1; case true { 3_uz } else { 4_uz }]
  }
)");

// A "case" giving a value as the repeated element takes the element's type, not the array's (open-bugs #61).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_case_expression_as_the_element_of_a_let, R"(
  fun f(c: Bool) -> Void {
    let a = [case c { 1_u8 } else { 2_u8 }; 3_uz]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_case_expression_as_the_element_of_a_return, R"(
  fun f(c: Bool) -> Arr[U8, 3_uz] {
    ret [case c { 1_u8 } else { 2_u8 }; 3_uz]
  }
)");

// "Void" is a zero-sized type: an array of them is laid out with no storage, its length intact.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_void_element, R"(
  fun v() -> Void { }
  fun f() -> Void {
    let a = [v(); 2_uz]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_void_element_through_an_inferred_generic, R"(
  fun v() -> Void { }
  fun f[T: std::copy::Copy](x: T) -> Void { let a = [x; 2_uz] }
  fun g() -> Void { f(v()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ArrayLiteralRepeatedElementAst,
  test_valid_void_element_in_a_cmp_function, R"(
  cmp fun v() -> Void { }
  cmp fun f() -> S32 {
    let a = [v(); 2_uz]
    ret 1_s32
  }
  cmp k: S32 = f()
)");

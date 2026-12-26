#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LoopConditionBooleanAst,
  test_invalid_invalid_expression,
  SppInvalidPrimaryExpressionError, R"(
  fun f() -> Void {
    loop Bool { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LoopConditionBooleanAst,
  test_invalid_non_boolean_type,
  SppExpressionNotBooleanError, R"(
  fun f() -> Void {
    loop 1 { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LoopConditionBooleanAst,
  test_valid_simple, R"(
  fun f() -> Void {
    let x = false
    loop x { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LoopConditionBooleanAst,
  test_valid_never_return, R"(
  fun f() -> ! {
    loop true { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LoopConditionBooleanAst,
  test_valid_else_block_matching_type, R"(
  fun f() -> Void {
    let mut x = loop false { exit "hello" } else { "goodbye" }
    x = "world"
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LoopConditionBooleanAst,
  test_invalid_else_block_mismatched_type,
  SppTypeMismatchError, R"(
  fun f() -> Void {
    let x = loop false { exit "hello" } else { 123 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LoopConditionBooleanAst,
  test_valid_else_block_after_iterations, R"(
  fun f() -> U32 {
    let mut i = 0_u32
    ret loop i < 10_u32 {
      case i == 20_u32 { exit i }
      i += 1_u32
    } else { 999_u32 }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LoopConditionBooleanAst,
  test_invalid_value_loop_missing_else,
  SppLoopMissingElseError, R"(
  fun f() -> U32 {
    let mut i = 0_u32
    ret loop i < 10_u32 {
      case i == 5_u32 { exit i }
      i += 1_u32
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LoopConditionBooleanAst,
  test_valid_value_loop_true_without_else, R"(
  fun f() -> U32 {
    ret loop true { exit 5_u32 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LoopConditionBooleanAst,
  test_valid_void_loop_without_else, R"(
  fun f() -> Void {
    let mut i = 0_u32
    loop i < 10_u32 {
      case i == 5_u32 { exit }
      i += 1_u32
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LoopConditionBooleanAst,
  test_invalid_value_loop_statement_without_else,
  SppLoopUnusedValueError, R"(
  fun f() -> Void {
    let mut i = 0_u32
    loop i < 10_u32 {
      case i == 5_u32 { exit i }
      i += 1_u32
    }
  }
)");

// A loop giving a value inside a larger expression takes its own type, not the type the whole expression is assigned to
// (open-bugs #61).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  LoopConditionBooleanAst,
  test_valid_loop_value_as_a_tuple_element, R"(
  fun f(n: U8) -> (U8, Bool) {
    let mut i = 0_u8
    ret (loop i < n { exit i } else { 9_u8 }, true)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LoopConditionBooleanAst,
  test_valid_loop_value_as_a_comparison_operand, R"(
  fun f(n: U8) -> Bool {
    let mut i = 0_u8
    ret (loop i < n { exit i } else { 9_u8 }) == 9_u8
  }
)");

// A value given to a loop nothing takes the value of is a mistake (E142), whether or not the loop could give one.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LoopConditionBooleanAst,
  test_invalid_value_loop_in_a_discarded_case_without_else,
  SppLoopUnusedValueError, R"(
  fun f(a: Bool) -> Void {
    let mut i = 0_u32
    case a {
      loop i < 10_u32 {
        case i == 5_u32 { exit i }
        i += 1_u32
      }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LoopConditionBooleanAst,
  test_invalid_loop_statement_else_with_a_value,
  SppTypeMismatchError, R"(
  fun f() -> Void {
    let mut a = true
    loop a { a = false } else { 5 }
    let z = 1
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LoopConditionBooleanAst,
  test_invalid_unused_loop_value_with_else,
  SppLoopUnusedValueError, R"(
  fun f() -> Void {
    let mut a = true
    loop a {
      a = false
      exit 1
    } else { 2 }
    let z = 1
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LoopConditionBooleanAst,
  test_invalid_unused_loop_true_value,
  SppLoopUnusedValueError, R"(
  fun f() -> Void {
    loop true { exit 5 }
    let z = 1
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LoopConditionBooleanAst,
  test_invalid_unused_loop_value_as_a_final_statement,
  SppLoopUnusedValueError, R"(
  fun f() -> Void {
    loop true { exit 5 }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LoopConditionBooleanAst,
  test_invalid_unused_outer_loop_value,
  SppLoopUnusedValueError, R"(
  fun f() -> Void {
    loop true {
      loop true { exit exit 5 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LoopConditionBooleanAst,
  test_valid_used_loop_values_and_bare_exits, R"(
  fun g() -> S32 {
    let x = loop true {
      loop true { exit exit 5 }
    }
    ret x
  }

  fun f(a: Bool) -> Void {
    let y = { loop true { exit 5 } }
    let z = case a { loop true { exit 1 } } else { 2 }
    let c = || { loop true { exit 3 } }
    loop true { exit }
    loop a { exit } else { }
    loop true { exit }
  }
)");

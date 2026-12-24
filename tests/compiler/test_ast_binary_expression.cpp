#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_2_args, R"(
  fun f() -> Void {
    let a = 1 + 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_3_args, R"(
  fun f() -> Void {
    let a = 1 + 2 + 3
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_add, R"(
  fun f() -> Void {
    let a = 1 + 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_sub, R"(
  fun f() -> Void {
    let a = 1 - 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_mul, R"(
  fun f() -> Void {
    let a = 1 * 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_div, R"(
  fun f() -> Void {
    let a = 1 / 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_rem, R"(
  fun f() -> Void {
    let a = 1 % 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_pow, R"(
  fun f() -> Void {
    let a = 1 ** 2_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_bit_and, R"(
  fun f() -> Void {
    let a = 1 & 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_bit_ior, R"(
  fun f() -> Void {
    let a = 1 | 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_bit_xor, R"(
  fun f() -> Void {
    let a = 1 ^ 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_bit_shl, R"(
  fun f() -> Void {
    let a = 1 << 2_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_operation_bit_shr, R"(
  fun f() -> Void {
    let a = 1 >> 2_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_comparison_eq, R"(
  fun f() -> Void {
    let a = 1 == 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_comparison_ne, R"(
  fun f() -> Void {
    let a = 1 != 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_comparison_le, R"(
  fun f() -> Void {
    let a = 1 <= 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_comparison_gt, R"(
  fun f() -> Void {
    let a = 1 > 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_comparison_ge, R"(
  fun f() -> Void {
    let a = 1 >= 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_logical_and, R"(
  fun f() -> Void {
    let a = true and false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_logical_or, R"(
  fun f() -> Void {
    let a = true or false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_compound_assignment, R"(
  fun f() -> Void {
    let mut a = 1
    a += 2
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  BinaryExpressionAst,
  test_invalid_compound_assignment_immutable_target,
  SppInvalidMutationError, R"(
  fun f() -> Void {
    let a = 1
    a += 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_comparison_collapse, R"(
  fun f() -> Void {
    let a = 1 < 2 < 3
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_comparison_collapse_symbolic_middle, R"(
  fun f() -> Void {
    let x = 2
    let a = 1 < x < 3
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_comparison_collapse_long_chain, R"(
  fun f() -> Void {
    let a = 1 < 2 < 3 < 4
  }
)");

// A chain is read as its lowered "and": the value it resolves to, never the
// hollow comparison it was lowered from (which printed as "(  )").
SPP_TEST_CMP_VALUES(
  BinaryExpressionAst,
  test_comp_time_comparison_chain_values, R"(
  cmp a: Bool = 1 < 2 < 3
  cmp b: Bool = 3 < 2 < 1
  cmp c: Bool = 1_s32 < 2_s32 <= 2_s32 < 5_s32
)", {"a", "true"}, {"b", "false"}, {"c", "true"});

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_comparison_collapse_mixed_operators, R"(
  fun f() -> Void {
    let a = 1 < 2 <= 3
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_lhs_folding, R"(
  use std::bignum::bigint::BigInt
  fun f(b: (BigInt, BigInt, BigInt, BigInt)) -> Void {
    let a = .. + b
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_rhs_folding, R"(
  use std::bignum::bigint::BigInt
  fun f(a: (BigInt, BigInt, BigInt, BigInt)) -> Void {
    let b = a + ..
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  BinaryExpressionAst,
  test_invalid_binary_lhs_value,
  SppInvalidPrimaryExpressionError, R"(
  fun f() -> Void {
    let a = std::bignum::bigint::BigInt + 2
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  BinaryExpressionAst,
  test_invalid_binary_rhs_value,
  SppInvalidPrimaryExpressionError, R"(
  use std::bignum::bigint::BigInt
  fun f() -> Void {
    let a = 1 + BigInt
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_lhs_folding_over_a_call, R"(
  use std::bignum::bigint::BigInt
  fun g() -> (BigInt, BigInt, BigInt) { ret (BigInt::from(1), BigInt::from(2), BigInt::from(3)) }
  fun f() -> Void {
    let a = .. + g()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_binary_rhs_folding_over_a_call, R"(
  fun g() -> (S32, S32, S32) { ret (1, 2, 3) }
  fun f() -> Void {
    let b = g() * ..
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  BinaryExpressionAst,
  test_invalid_binary_non_tuple_lhs_folding,
  SppMemberAccessNonIndexableError, R"(
  use std::bignum::bigint::BigInt
  fun f(b: BigInt) -> Void {
    let a = .. + b
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  BinaryExpressionAst,
  test_invalid_binary_non_tuple_rhs_folding,
  SppMemberAccessNonIndexableError, R"(
  use std::bignum::bigint::BigInt
  fun f(a: BigInt) -> Void {
    let b = a + ..
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  BinaryExpressionAst,
  test_invalid_binary_tuple_0_elem_lhs_folding,
  SppInvalidBinaryFoldExpressionError, R"(
  fun f(a: ()) -> Void {
    let b = .. + a
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  BinaryExpressionAst,
  test_invalid_binary_tuple_1_elem_lhs_folding,
  SppInvalidBinaryFoldExpressionError, R"(
  fun f(a: (S32,)) -> Void {
    let b = .. + a
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  BinaryExpressionAst,
  test_invalid_binary_tuple_0_elem_rhs_folding,
  SppInvalidBinaryFoldExpressionError, R"(
  fun f(a: ()) -> Void {
    let b = a + ..
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  BinaryExpressionAst,
  test_invalid_binary_tuple_1_elem_rhs_folding,
  SppInvalidBinaryFoldExpressionError, R"(
  fun f(a: (S32,)) -> Void {
    let b = a + ..
  }
)");

// A fold reads each element off its operand, so the operand is evaluated once ("expr_utils::HoistOnce"): a place, a
// field path included ("self.items"), is read where it is, as a spread reads it, not copied into a temporary first.
// Moving non-copy elements out of an owned receiver's field in place is a move of each (next-steps.md N14.5).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_folds_over_a_field_place, R"(
  cls H {
    !public items: (S32, S32, S32)
    !public names: (Str, Str)
  }

  fun twice(x: S32) -> S32 {
    ret x + x
  }

  fun size(s: Str) -> USize {
    let n = s.len()
    ret n
  }

  sup H {
    !public fun total(&self) -> S32 {
      let r = twice(self.items)..
      ret (.. + self.items) + (.. + r)
    }

    !public fun sizes(self) -> USize {
      let r = size(self.names)..
      ret r.0 + r.1
    }
  }
)");

// A comparison's fold is a chain: "t.0 < t.1 < t.2", the "and" of its pairs. A fold of three or more stopped the
// compiler (the chain was combined into an "and" with no method to map it to).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_comparison_fold_is_a_chain, R"(
  fun f() -> Bool {
    let t = (1_u32, 2_u32, 3_u32, 4_u32)
    let up = .. < t
    let down = t > ..
    ret up
  }
)");

// A chain's middle operands are evaluated once each, in order, and only as far as the chain is true.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  BinaryExpressionAst,
  test_valid_comparison_chain_with_calls_as_operands, R"(
  fun g(x: U32) -> U32 { ret x }

  fun f() -> Bool {
    ret g(1_u32) < g(2_u32) <= g(2_u32) < g(3_u32)
  }
)");

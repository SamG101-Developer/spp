#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_valid_bit_not_on_a_literal, R"(
  fun f() -> Void {
    let a: S32 = ~5
    let b: U64 = ~0_u64
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_valid_bit_not_on_a_variable, R"(
  fun f(x: U32) -> U32 {
    ret ~x
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_valid_bit_not_on_a_boolean, R"(
  fun f(b: Bool) -> Bool {
    ret ~b
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_valid_bit_not_applied_twice, R"(
  fun f(x: U8) -> U8 {
    ret ~~x
  }
)");

// "~" binds tighter than every binary operator: "~a & b" is "(~a) & b".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_valid_bit_not_binds_tighter_than_binary, R"(
  fun f(a: U32, b: U32) -> U32 {
    ret ~a & b | ~b
  }
)");

// "~" applies to the whole postfix expression: "~x.bit_and(1)" is "~(x.bit_and(1))".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_valid_bit_not_over_a_postfix_expression, R"(
  fun f(x: U32) -> U32 {
    ret ~x.bit_and(1_u32)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_valid_bit_not_on_a_dereferenced_borrow, R"(
  fun f(x: &U16) -> U16 {
    ret ~x@
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_valid_bit_not_in_a_compound_assignment, R"(
  fun f(mask: U32) -> U32 {
    let mut x = 0xff_u32
    x &= ~mask
    ret x
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_valid_bit_not_on_a_user_type, R"(
  cls Mask { !public bits: U8 }

  sup Mask ext std::ops::bit_not::BitNot {
    fun bit_not(self) -> Mask {
      ret Mask(bits=~self.bits)
    }
  }

  fun f() -> U8 {
    let m = ~Mask(bits=1_u8)
    ret m.bits
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_valid_bit_not_on_a_user_type_other_ret, R"(
  cls Mask { !public bits: U8 }

  sup Mask ext std::ops::bit_not::BitNot[U8] {
    fun bit_not(self) -> U8 {
      ret ~self.bits
    }
  }

  fun f() -> U8 {
    ret ~Mask(bits=1_u8)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_valid_bit_not_in_a_generic, R"(
  fun flip[T: std::ops::bit_not::BitNot](x: T) -> T {
    ret ~x
  }

  fun f() -> Void {
    let a = flip(1_u32)
    let b = flip(true)
  }
)");

// A comp argument folds as the call it maps to, so "A[~0_u32]" is "A[4294967295_u32]".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_valid_bit_not_in_a_comp_argument, R"(
  cls A[cmp n: U32] { }

  fun f() -> Void {
    let mut a = A[~0_u32]()
    a = A[4294967295_u32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_invalid_bit_not_comp_argument_mismatch, SppTypeMismatchError, R"(
  cls A[cmp n: U32] { }

  fun f() -> Void {
    let mut a = A[~0_u32]()
    a = A[0_u32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_invalid_bit_not_on_a_type_without_it, SppIdentifierUnknownError, R"(
  cls X { }

  fun f() -> Void {
    let a = ~X()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_invalid_bit_not_on_a_float, SppIdentifierUnknownError, R"(
  fun f() -> Void {
    let a = ~1.5_f64
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_invalid_bit_not_on_a_type, SppInvalidPrimaryExpressionError, R"(
  fun f() -> Void {
    let a = ~Bool
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_invalid_bit_not_result_type, SppTypeMismatchError, R"(
  fun f(x: U32) -> U64 {
    ret ~x
  }
)");

// "bit_not" takes "self", so "~" moves a value that is not "Copy".
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  UnaryExpressionOperatorBitNotAst,
  test_invalid_bit_not_moves_its_operand, SppUninitializedMemoryUseError, R"(
  cls Mask { !public bits: U8 }

  sup Mask ext std::ops::bit_not::BitNot {
    fun bit_not(self) -> Mask {
      ret Mask(bits=~self.bits)
    }
  }

  fun f() -> Void {
    let m = Mask(bits=1_u8)
    let n = ~m
    let o = m
  }
)");

SPP_TEST_CMP_VALUES(
  UnaryExpressionOperatorBitNotAst,
  test_comp_time_bit_not, R"(
  cmp signed: S32 = ~5
  cmp unsigned: U32 = ~15_u32
  cmp twice: U8 = ~~7_u8
  cmp boolean: Bool = ~true
  cmp masked: U32 = 0xff_u32 & ~0x0f_u32
)", {"signed", "-6_s32"}, {"unsigned", "4294967280_u32"}, {"twice", "7_u8"}, {"boolean", "false"},
  {"masked", "240_u32"});

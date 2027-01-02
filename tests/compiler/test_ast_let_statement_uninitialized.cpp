#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LetStatementUninitializedAst,
  test_valid_uninitialized, R"(
  fun f() -> Void {
    let x: Bool
    x = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LetStatementUninitializedAst,
  test_valid_initialize_then_use, R"(
  fun f() -> Void {
    let x: Bool
    x = false
    let y = x
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LetStatementUninitializedAst,
  test_invalid_use_before_initialization,
  SppUninitializedMemoryUseError, R"(
  fun f() -> Void {
    let x: Bool
    let y = x
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LetStatementUninitializedAst,
  test_valid_conv_mov, R"(
  fun f(b: Bool) -> Void {
    let mut x: Bool
    x = b
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LetStatementUninitializedAst,
  test_valid_conv_mut, R"(
  fun f(b: &mut Bool) -> Void {
    let mut x: &mut Bool
    x = b
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LetStatementUninitializedAst,
  test_valid_conv_ref, R"(
  fun f(b: &Bool) -> Void {
    let mut x: &Bool
    x = b
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LetStatementUninitializedAst,
  test_valid_variant_type, R"(
  fun f() -> Void {
    let x: StrView or Bool
    x = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LetStatementUninitializedAst,
  test_valid_uninitialised_alias, R"(
  cls Q { !public x: S32 }
  fun g() -> Void {
    let Q(x as a): Q
    a = 4_s32
    let r = a
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LetStatementUninitializedAst,
  test_invalid_read_of_an_uninitialised_alias,
  SppUninitializedMemoryUseError, R"(
  cls Q { !public x: S32 }
  fun g() -> Void {
    let Q(x as a): Q
    let y = a
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LetStatementUninitializedAst,
  test_invalid_read_of_an_uninitialised_nested_attribute,
  SppUninitializedMemoryUseError, R"(
  cls P2 { !public p: (S32, S32) }
  fun g() -> Void {
    let P2(p=(a, b)): P2
    let y = a
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LetStatementUninitializedAst,
  test_valid_uninitialised_nested_attribute, R"(
  cls P2 { !public p: (S32, S32) }
  fun g() -> Void {
    let P2(p=(a, b)): P2
    a = 4_s32
    b = 5_s32
    let r = a * 10_s32 + b
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LetStatementUninitializedAst,
  test_invalid_uninitialised_name_twice,
  SppIdentifierDuplicateError, R"(
  fun g() -> Void {
    let (a, a): (S32, S32)
  }
)");

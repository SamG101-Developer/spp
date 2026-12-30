#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompAst,
  test_invalid_required_convention_mut,
  SppSecondClassBorrowViolationError, R"(
  fun f[cmp n: &mut Bool]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompAst,
  test_invalid_required_convention_ref,
  SppSecondClassBorrowViolationError, R"(
  fun f[cmp n: &Bool]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompAst,
  test_invalid_optional_convention_mut,
  SppSecondClassBorrowViolationError, R"(
  fun f[cmp n: &mut Bool = false]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompAst,
  test_invalid_optional_convention_ref,
  SppSecondClassBorrowViolationError, R"(
  fun f[cmp n: &Bool = false]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompAst,
  test_invalid_variadic_convention_mut,
  SppSecondClassBorrowViolationError, R"(
  fun f[cmp ..n: &Bool]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompAst,
  test_invalid_variadic_convention_ref,
  SppSecondClassBorrowViolationError, R"(
  fun f[cmp ..n: &mut Bool]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterCompAst,
  test_valid_required,
  R"(
  fun f[cmp n: Bool]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterCompAst,
  test_valid_optional,
  R"(
  fun f[cmp n: Bool = false]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterCompAst,
  test_valid_variadic,
  R"(
  fun f[cmp ..n: Bool]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompAst,
  test_invalid_optional_default_type_mismatch,
  SppTypeMismatchError, R"(
  fun f[cmp n: USize = false]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterCompGenericClass,
  test_valid_comp_parameter_typed_by_the_class_generic, R"(
  !public cls Box[T] { !public v: T }
  sup [T: std::copy::Copy] Box[T] ext std::copy::Copy { }
  sup [T: std::copy::Copy] Box[T] {
    !public fun g[cmp p: Box[T]](&self) -> Void { }
  }
  fun f() -> Void {
    let b = Box(v=1)
    b.g[Box(v=2)]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompAst,
  test_invalid_unused_default_dividing_by_zero,
  SppDivisionByZeroError, R"(
  cls B[cmp n: USize = 7_uz / 0_uz] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterCompAst,
  test_valid_unused_default_reading_a_constant_written_after_it, R"(
  cls B[cmp n: USize = k * 2_uz] { }
  cmp k: USize = 1_uz + 2_uz
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_invalid_default_is_a_value_of_its_class,
  SppGenericInstantiationDepthError, R"(
  cls Ma[cmp n: Ma = Ma()] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_invalid_defaults_are_values_of_each_others_classes,
  SppGenericInstantiationDepthError, R"(
  cls Ma[cmp n: Mb = Mb()] { }
  cls Mb[cmp m: Ma = Ma()] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_invalid_default_calls_a_function_that_leaves_it_out,
  SppCompTimeConstantError, R"(
  cls Ma[cmp n: U32 = f()] { }
  cmp fun f() -> U32 {
    let a = Ma()
    ret 4_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_valid_default_is_a_value_of_another_class, R"(
  cls P { }
  cls Ma[cmp n: P = P()] { }
  fun f(a: Ma) -> Void { }
  fun g() -> Void { f(Ma()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_invalid_default_is_a_value_of_its_class_with_the_type_given,
  SppGenericInstantiationDepthError, R"(
  cls Ma[T, cmp n: Ma[T] = Ma[T]()] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_invalid_default_is_a_value_of_its_class_through_an_alias,
  SppGenericInstantiationDepthError, R"(
  type X = Ma
  cls Ma[cmp n: X = X()] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_invalid_default_calls_its_own_function,
  SppGenericInstantiationDepthError, R"(
  cmp fun f[cmp n: U32 = f()]() -> U32 { ret n }
  fun g() -> Void { let a = f() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_invalid_default_is_a_constant_that_leaves_it_out,
  SppCompTimeConstantError, R"(
  cls Ma[cmp n: U32 = k] { }
  cmp k: U32 = g()
  cmp fun g() -> U32 {
    let a = Ma()
    ret 4_u32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_invalid_default_reads_a_field_of_a_class_that_holds_it,
  SppCompTimeConstantError, R"(
  cls Ma[cmp n: U32 = Q().v] { }
  cls Q {
    !public v: U32
    !public w: Opt[Ma]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_invalid_default_needs_a_type_default_that_needs_it,
  SppCompTimeConstantError, R"(
  cls Ma[cmp n: Mb = Mb()] { }
  cls Mb[T = Ma] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_invalid_default_needs_a_type_default_that_needs_it_above,
  SppCompTimeConstantError, R"(
  cls Mb[T = Ma] { }
  cls Ma[cmp n: Mb = Mb()] { }
  fun f(a: Ma) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_valid_default_is_a_constant_of_its_class, R"(
  cls Ma[cmp n: U32 = Ma::k] { }
  sup Ma { !public cmp k: U32 = 3_u32 }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterCompDefaultOnAsk,
  test_valid_default_uses_its_class_with_the_argument_given, R"(
  cls Ma[cmp n: U32 = 1_u32, cmp m: Bool = g[2_u32]()] { }
  cmp fun g[cmp k: U32]() -> Bool {
    let a = Ma[k, true]()
    ret true
  }
  fun f() -> Void { let a = Ma() }
)");

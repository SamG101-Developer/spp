#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_comp_arg_matches_usize, R"(
  cls A[cmp n: USize] { }

  fun g() -> Void {
    let x = A[123_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_comp_arg_type_mismatch,
  SppTypeMismatchError, R"(
  cls A[cmp n: USize] { }

  fun g() -> Void {
    let x = A[123]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_comp_arg_generic_type_matches, R"(
  cls A[T, cmp n: T] { }

  fun g() -> Void {
    let x = A[USize, 123_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_comp_arg_generic_type_mismatch,
  SppTypeMismatchError, R"(
  cls A[T, cmp n: T] { }

  fun g() -> Void {
    let x = A[USize, true]()
  }
)");

// FIXED (the test itself also left "x" unconsumed)
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_reverse_infer_type_from_comp_arg, R"(
  cls A[T, cmp n: T] { }

  fun g() -> Void {
    let x = A[n=123_uz]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_reverse_infer_type_from_comp_arg_verified, R"(
  cls A[T, cmp n: T] { !public a: T }

  fun g() -> Void {
    let mut x = A[n=123_uz](a=0_uz)
    x.a = 456_uz
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_reverse_infer_wrong_attribute_type,
  SppTypeMismatchError, R"(
  cls A[T, cmp n: T] { a: T }

  fun g() -> Void {
    let x = A[n=123_uz](a=true)
  }
)");

// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_reverse_infer_type_from_comp_arg_function, R"(
  fun f[T, cmp n: T]() -> T { ret T() }

  fun g() -> Void {
    let mut x = f[n=123_uz]()
    x = 456_uz
  }
)");

// Comp-to-type inference: a comp value's type binds the type parameter its parameter is declared with, wherever the
// argument is written and however it is spelled.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_infer_type_from_comp_arg_in_a_return_type, R"(
  cls A[T, cmp n: T] { }
  fun h() -> A[n=1_uz] { ret A[n=1_uz]() }
  fun g() -> Void { std::mem::ops::drop(h()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_infer_type_from_comp_arg_in_an_attribute_type, R"(
  cls A[T, cmp n: T] { }
  cls B { a: A[n=1_uz] }
  fun g() -> Void { std::mem::ops::drop(B()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_infer_type_from_positional_comp_arg, R"(
  cls A[T, cmp n: T] { }
  fun g() -> Void { std::mem::ops::drop(A[123_uz]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_infer_type_from_folded_comp_expression_arg, R"(
  cls A[T, cmp n: T] { }
  fun g() -> Void { std::mem::ops::drop(A[n=1_uz + 2_uz]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_infer_type_from_variadic_comp_args, R"(
  cls V[T, cmp ..n: T] { }
  fun g() -> Void { std::mem::ops::drop(V[1_uz, 2_uz]()) }
)");

// A template's comp pack forwarded whole ("V[ns]") offers its elements' type, what the pack declares ("USize"), not
// the open tuple it is as a whole (next-steps.md N14.1/N14.2).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_infer_type_from_a_forwarded_comp_pack, R"(
  cls V[T, cmp ..n: T] { }
  fun f[cmp ..ns: USize]() -> Void { std::mem::ops::drop(V[ns]()) }
  fun g() -> Void { f[1_uz, 2_uz]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_infer_type_from_mixed_variadic_comp_args,
  SppTypeMismatchError, R"(
  cls V[T, cmp ..n: T] { }
  fun g() -> Void { std::mem::ops::drop(V[1_uz, true]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_comp_arg_against_an_explicit_type,
  SppTypeMismatchError, R"(
  cls A[T, cmp n: T] { }
  fun g() -> Void { std::mem::ops::drop(A[T=Bool, n=1_uz]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_infer_type_from_comp_arg_flows_into_the_result, R"(
  cls A[T, cmp n: T] { }
  fun f[T, cmp n: T]() -> A[T, n] { ret A[T, n]() }
  fun g() -> Void {
    let x: A[USize, 5_uz] = f[n=5_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_infer_type_from_comp_arg_flows_into_the_wrong_result,
  SppTypeMismatchError, R"(
  cls A[T, cmp n: T] { }
  fun f[T, cmp n: T]() -> A[T, n] { ret A[T, n]() }
  fun g() -> Void {
    let x: A[U32, 5_u32] = f[n=5_uz]()
    std::mem::ops::drop(x)
  }
)");

// Type-to-comp inference: a comp parameter written into a parameter's type is bound from the argument's type, and
// from there can bind a type parameter in turn.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_infer_comp_from_a_class_argument, R"(
  cls A2[cmp n: USize] { }
  fun f[cmp n: USize](a: A2[n]) -> USize {
    ret n
  }
  fun g() -> Void { let x: USize = f(A2[3_uz]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_infer_comp_then_type_from_a_class_argument, R"(
  cls C[T, cmp n: T] { }
  fun f[U, cmp m: U](c: C[U, m]) -> C[U, m] { ret c }
  fun g() -> Void {
    let x: C[USize, 4_uz] = f(C[n=4_uz]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_infer_comp_conflicting_across_arguments,
  SppFunctionCallNoValidSignaturesError, R"(
  cls A2[cmp n: USize] { }
  fun f[cmp n: USize](a: A2[n], b: A2[n]) -> Void {
    std::mem::ops::drop(a)
    std::mem::ops::drop(b)
  }
  fun g() -> Void { f(A2[1_uz](), A2[2_uz]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_infer_comp_from_an_array_size, R"(
  fun f[T, cmp n: USize](a: Arr[T, n]) -> USize {
    ret n
  }
  fun g() -> Void { let x = f([1, 2, 3]) }
)");

// Checking the open "n + 1_uz" in the template's signature instantiated "USize::add" before the template
// resolved its own "self: Self", so the instance kept a bare "Self" and "uadd[Self]" reached "intrinsics.spp" (E26).
// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_comp_expression_arg_distinct_per_binding, R"(
  cls A[cmp n: USize] { }

  fun f[cmp n: USize]() -> A[n + 1_uz] { ret A[n + 1_uz]() }

  fun g() -> Void {
    let x: A[2_uz] = f[1_uz]()
    let y: A[3_uz] = f[2_uz]()
  }
)");

// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_comp_expression_in_a_signature_with_no_call, R"(
  cls A[cmp n: USize] { }
  fun f[cmp n: USize]() -> A[n + 1_uz] { ret A[n + 1_uz]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_comp_expression_arg_folds_literals, R"(
  cls A[cmp n: USize] { }

  fun g() -> Void {
    let x: A[4_uz] = A[2_uz + 2_uz]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_comp_expression_arg_parenthesised, R"(
  cls A[cmp n: USize] { }

  fun g() -> Void {
    let x: A[6_uz] = A[(1_uz + 2_uz) * 2_uz]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_comp_expression_arg_array_size, R"(
  fun g() -> Void {
    let a: Arr[S32, 1_uz + 2_uz] = [1, 2, 3]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_comp_expression_arg_comparison_is_bool, R"(
  cls B[cmp b: Bool] { }

  fun g() -> Void {
    let x: B[true] = B[1_uz < 2_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_comp_expression_arg_value_mismatch,
  SppTypeMismatchError, R"(
  cls A[cmp n: USize] { }

  fun g() -> Void {
    let x: A[3_uz] = A[1_uz + 1_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_comp_expression_arg_overflow,
  SppIntegerOutOfBoundsError, R"(
  cls C[cmp n: U8] { }

  fun g() -> Void {
    let x = C[255_u8 + 1_u8]()
  }
)");

// A "cmp fun" call is a comp-time value anywhere one is: a generic argument (positional or keyword), a comp
// parameter's default, an array type's size. Each is compared with the type spelled with the literal it folds to, so
// it has to be evaluated, not only accepted. A call to a runtime function there is not a comp-time value (E3).

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_cmp_fun_call_as_a_positional_comp_argument, R"(
  cls A[cmp n: USize] { }
  cmp fun ct() -> USize { ret 3_uz }

  fun g() -> Void {
    let x: A[3_uz] = A[ct()]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_cmp_fun_call_as_a_keyword_comp_argument, R"(
  cls A[cmp n: USize] { }
  cmp fun ct() -> USize { ret 3_uz }

  fun g() -> Void {
    let x: A[3_uz] = A[n=ct()]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_cmp_fun_call_with_an_argument_as_a_comp_argument, R"(
  cls A[cmp n: USize] { }
  cmp fun twice(x: USize) -> USize { ret x * 2_uz }

  fun g() -> Void {
    let x: A[4_uz] = A[twice(2_uz)]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_cmp_fun_call_as_a_comp_parameter_default, R"(
  cmp fun ct() -> USize { ret 3_uz }
  cls B[cmp n: USize = ct()] { }

  fun g() -> Void {
    let y: B[3_uz] = B()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_cmp_fun_call_as_an_array_type_size, R"(
  cmp fun ct() -> USize { ret 3_uz }

  fun g() -> Void {
    let a: [S32; ct()] = [1, 2, 3]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_call_as_a_positional_comp_argument,
  SppCompTimeConstantError, R"(
  cls A[cmp n: USize] { }
  fun rt() -> USize { ret 3_uz }

  fun g() -> Void {
    let x = A[rt()]()
    std::mem::ops::drop(x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_call_as_a_keyword_comp_argument,
  SppCompTimeConstantError, R"(
  cls A[cmp n: USize] { }
  fun rt() -> USize { ret 3_uz }

  fun g() -> Void {
    let x = A[n=rt()]()
    std::mem::ops::drop(x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_call_as_a_comp_parameter_default,
  SppCompTimeConstantError, R"(
  fun rt() -> USize { ret 3_uz }
  cls B[cmp n: USize = rt()] { }

  fun g() -> Void {
    let y = B()
    std::mem::ops::drop(y)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_call_as_an_array_type_size,
  SppCompTimeConstantError, R"(
  fun rt() -> USize { ret 3_uz }

  fun g() -> Void {
    let a: [S32; rt()] = [1, 2, 3]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_comp_expression_arg_division_by_zero,
  SppDivisionByZeroError, R"(
  cls A[cmp n: USize] { }

  fun g() -> Void {
    let x = A[7_uz / 0_uz]()
    std::mem::ops::drop(x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_comp_expression_arg_remainder_by_zero,
  SppDivisionByZeroError, R"(
  cls A[cmp n: USize] { }

  fun g() -> Void {
    let x = A[7_uz % 0_uz]()
    std::mem::ops::drop(x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_comp_expression_arg_float_division_by_zero,
  SppDivisionByZeroError, R"(
  cls A[cmp n: F32] { }

  fun g() -> Void {
    let x = A[1.0_f32 / 0.0_f32]()
    std::mem::ops::drop(x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_comp_expression_arg_shift_too_wide,
  SppShiftAmountOutOfBoundsError, R"(
  cls A[cmp n: U8] { }

  fun g() -> Void {
    let x = A[1_u8 << 9_u32]()
    std::mem::ops::drop(x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_comp_expression_arg_division_by_zero_once_bound,
  SppDivisionByZeroError, R"(
  cls A[cmp n: USize] { }

  fun f[cmp m: USize]() -> Void {
    let x = A[m / 0_uz]()
    std::mem::ops::drop(x)
  }

  fun g() -> Void {
    f[4_uz]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_comp_expression_arg_float_remainder, R"(
  cls A[cmp n: F32] { }

  fun g() -> Void {
    let x: A[1.0_f32] = A[5.0_f32 % 2.0_f32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_comp_expression_arg_bool_bitwise, R"(
  cls A[cmp b: Bool] { }

  fun g() -> Void {
    let x: A[true] = A[true ^ false]()
    let y: A[true] = A[true | false]()
    let z: A[false] = A[true & false]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_cmp_fun_bool_ops_match_comp_expression_arg, R"(
  cls A[cmp b: Bool] { }
  cmp fun eq() -> Bool { ret true == false }
  cmp fun xor() -> Bool { ret true ^ false }

  fun g() -> Void {
    let x: A[false == true] = A[eq()]()
    let y: A[true ^ false] = A[xor()]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_variant_array_literal_as_a_comp_argument, R"(
  cls A[cmp n: [Opt[U64]; 2_uz]] { }

  fun g() -> Void {
    let x = A[[Some(val=1_u64), None]]()
  }
)");

// The type of a signature is analysed again once it is solved: its
// arguments still have their parameters' types to meet.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_variant_array_literal_as_a_comp_argument_in_a_signature, R"(
  cls A[cmp n: [Opt[U64]; 2_uz]] { }
  cls B { x: A[[None, Some(val=1_u64)]] }
  type C = A[[None, Some(val=2_u64)]]

  fun f(a: &A[[None, Some(val=3_u64)]], c: &C) -> A[[Some(val=4_u64), None]] {
    ret A[[Some(val=4_u64), None]]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_variant_array_literal_as_a_comp_default_in_a_signature, R"(
  cls A[cmp n: [Opt[U64]; 2_uz] = [None, Some(val=1_u64)]] { }

  fun f(a: &A) -> A { ret A() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_variant_array_literal_as_a_function_comp_default, R"(
  fun f[cmp n: [Opt[U64]; 2_uz] = [None, Some(val=1_u64)]]() -> Void { }

  fun g() -> Void { f() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_array_of_variant_tuples_as_a_comp_argument_in_a_signature, R"(
  cls A[cmp n: [(Opt[U64], U8); 2_uz]] { }

  fun f(a: &A[[(None, 1_u8), (Some(val=3_u64), 2_u8)]]) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_variant_array_literal_as_a_comp_argument_in_a_signature,
  SppTypeMismatchError, R"(
  cls A[cmp n: [Opt[U64]; 2_uz]] { }

  fun f(a: &A[[None, Some(val=true)]]) -> Void { }
)");

// Todo: "ExpectedCompTypeOf" gives no type to a parameter whose own
//  names another generic, though "T" is given (open bug 136).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  DISABLED_test_valid_variant_array_literal_for_a_parameter_typed_by_a_generic, R"(
  cls A[T, cmp n: [Opt[T]; 2_uz]] { }

  fun f(a: &A[U64, [None, Some(val=1_u64)]]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_variant_array_constant_as_a_comp_argument_read_again, R"(
  cls A[cmp n: [Opt[U64]; 2_uz]] { }
  cmp k: [Opt[U64]; 2_uz] = [Some(val=1_u64), None]

  fun g() -> Void {
    let x = A[k]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_variant_array_cmp_fun_call_as_a_comp_argument, R"(
  cls A[cmp n: [Opt[U64]; 2_uz]] { }
  cmp fun mk() -> [Opt[U64]; 2_uz] { ret [Some(val=1_u64), None] }

  fun g() -> Void {
    let x = A[mk()]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_variant_array_literal_as_a_function_comp_argument, R"(
  fun f[cmp n: [Opt[U64]; 2_uz]]() -> Void { }

  fun g() -> Void {
    f[[Some(val=1_u64), None]]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_variant_array_keyword_function_comp_argument, R"(
  fun f[cmp n: [Opt[U64]; 2_uz]]() -> Void { }

  fun g() -> Void {
    f[n=[Some(val=1_u64), None]]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_array_comp_argument_element_not_of_the_parameter_type,
  SppTypeMismatchError, R"(
  cls A[cmp n: [Opt[U64]; 2_uz]] { }

  fun g() -> Void {
    let x = A[[Some(val=1_u64), 5_u64]]()
    std::mem::ops::drop(x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_array_function_comp_argument_element_not_of_the_parameter_type,
  SppTypeMismatchError, R"(
  fun f[cmp n: [Opt[U64]; 2_uz]]() -> Void { }

  fun g() -> Void {
    f[[Some(val=1_u64), 5_u64]]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_array_argument_substituted_in_a_field_type, R"(
  cls A[cmp xs: [U64; 2_uz]] { }
  cls B[cmp n: U64] { !public a: A[[n, 2_u64]] }

  fun g() -> Void {
    let b = B[1_u64](a=A[[1_u64, 2_u64]]())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_array_argument_is_its_value_not_its_spelling, R"(
  cls A[cmp xs: [U64; 2_uz]] { }

  fun g() -> Void {
    let x: A[[1_u64, 2_u64]] = A[[0x1_u64, 2_u64]]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_repeated_array_argument_is_its_copies, R"(
  cls A[cmp xs: [U64; 2_uz]] { }

  fun g() -> Void {
    let x: A[[1_u64, 1_u64]] = A[[1_u64; 2_uz]]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_array_arguments_of_different_values,
  SppTypeMismatchError, R"(
  cls A[cmp xs: [U64; 2_uz]] { }

  fun g() -> Void {
    let x: A[[1_u64, 2_u64]] = A[[2_u64, 1_u64]]()
  }
)");

// A repeated array too long to write out as a key is keyed by its spelling: an error, not an abort.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_repeated_array_argument_too_long_to_expand,
  SppTypeMismatchError, R"(
  cls A[cmp n: [U8; 3_uz]] { }

  fun f() -> Void {
    let a = A[[0_u8; 18446744073709551615_uz]]()
  }
)");

// An empty repeated array keeps its spelling as a key: there is no element to rebuild an explicit literal from.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_repeated_array_argument_of_no_elements, R"(
  fun f[T, cmp xs: Arr[T, 0_uz]]() -> Void { }

  fun g() -> Void {
    f[xs=[0_s32; 0_uz]]()
  }
)");

// "-0.0" and "0.0" are distinct values: a function over one returns the other's sign otherwise ("CompKey::NegativeZero").
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_comp_arg_negative_zero_is_not_zero,
  SppTypeMismatchError, R"(
  cls A[cmp n: F32] { }

  fun g() -> Void {
    let x: A[0.0_f32] = A[-0.0_f32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_comp_arg_negative_zero_is_itself, R"(
  cls A[cmp n: F32] { }

  fun g() -> Void {
    let x: A[-0.0_f32] = A[-0.0_f32]()
    let y: A[0.0_f32] = A[0.0_f32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_object_comp_arg_attribute_left_out_is_its_default, R"(
  cls Foo {
    !public a: U32
    !public b: U32 = 7_u32
    !public c: U32
  }
  cls F[cmp f: Foo] { }

  fun g() -> Void {
    let x: F[Foo(a=1_u32)] = F[Foo(a=1_u32, b=7_u32)]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_object_comp_arg_attributes_in_any_order_and_zero_filled, R"(
  cls Foo {
    !public a: U32
    !public b: U32 = 7_u32
    !public c: U32
  }
  cls F[cmp f: Foo] { }

  fun g() -> Void {
    let x: F[Foo(a=1_u32)] = F[Foo(c=0_u32, b=7_u32, a=0x1_u32)]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_object_comp_arg_attribute_not_its_default,
  SppTypeMismatchError, R"(
  cls Foo {
    !public a: U32
    !public b: U32 = 7_u32
    !public c: U32
  }
  cls F[cmp f: Foo] { }

  fun g() -> Void {
    let x: F[Foo(a=1_u32)] = F[Foo(a=1_u32, b=8_u32)]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_object_comp_arg_autofilled, R"(
  cls Foo {
    !public a: U32
    !public b: U32 = 7_u32
    !public c: U32
  }
  cls F[cmp f: Foo] { }
  cmp k: Foo = Foo(a=5_u32, b=8_u32, c=9_u32)

  fun g() -> Void {
    let x: F[Foo(a=1_u32, ..k)] = F[Foo(a=1_u32, b=8_u32, c=9_u32)]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_object_constant_comp_arg_is_its_value, R"(
  cls Foo {
    !public a: U32
    !public b: U32 = 7_u32
    !public c: U32
  }
  cls F[cmp f: Foo] { }
  cmp k: Foo = Foo(a=1_u32)

  fun g() -> Void {
    let x: F[k] = F[Foo(a=1_u32, b=7_u32, c=0_u32)]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_object_comp_arg_binds_a_parameter, R"(
  cls A[cmp o: Opt[U64]] { }
  fun f[cmp n: U64](a: A[Some(val=n)]) -> U64 { ret n }

  fun g() -> Void {
    let v = f(A[Some(val=5_u64)]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_object_comp_arg_of_another_type_binds_nothing,
  SppFunctionCallNoValidSignaturesError, R"(
  cls A[cmp o: Opt[U64]] { }
  cmp none: Opt[U64] = None
  fun f[cmp n: U64](a: A[Some(val=n)]) -> U64 { ret n }

  fun g() -> Void {
    let v = f(A[none]())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_object_comp_arg_substituted_in_a_field_type, R"(
  cls A[cmp o: Opt[U64]] { }
  cls B[cmp n: U64] { !public a: A[Some(val=n)] }

  fun g() -> Void {
    let b = B[1_u64](a=A[Some(val=1_u64)]())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_nested_object_comp_arg_binds_one_parameter_twice, R"(
  cls Foo {
    !public a: U32
    !public b: U32 = 7_u32
    !public c: U32
  }
  cls F[cmp f: Foo] { }
  cls Out {
    !public f: Foo
    !public o: Opt[U32]
  }
  cls P[cmp p: Out] { }
  fun give[cmp n: U32](x: P[Out(f=Foo(a=n), o=Some(val=n))]) -> U32 { ret n }

  fun g() -> Void {
    let v = give(P[Out(o=Some(val=2_u32), f=Foo(b=7_u32, a=2_u32))]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_nested_object_comp_arg_binds_two_values,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Foo {
    !public a: U32
    !public b: U32 = 7_u32
    !public c: U32
  }
  cls F[cmp f: Foo] { }
  cls Out {
    !public f: Foo
    !public o: Opt[U32]
  }
  cls P[cmp p: Out] { }
  fun give[cmp n: U32](x: P[Out(f=Foo(a=n), o=Some(val=n))]) -> U32 { ret n }

  fun g() -> Void {
    let v = give(P[Out(o=Some(val=3_u32), f=Foo(b=7_u32, a=2_u32))]())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_attribute_of_an_object_comp_param_as_a_comp_arg, R"(
  cls Foo {
    !public a: U32
    !public b: U32 = 7_u32
    !public c: U32
  }
  cls F[cmp f: Foo] { }
  cls N[cmp n: U32] { }
  fun f[cmp p: Foo](x: N[p.b]) -> Void { }

  fun g() -> Void {
    f[Foo(a=1_u32)](N[7_u32]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_attribute_of_an_object_comp_param_as_a_comp_arg,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Foo {
    !public a: U32
    !public b: U32 = 7_u32
    !public c: U32
  }
  cls F[cmp f: Foo] { }
  cls N[cmp n: U32] { }
  fun f[cmp p: Foo](x: N[p.b]) -> Void { }

  fun g() -> Void {
    f[Foo(a=1_u32)](N[8_u32]())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_object_comp_arg_with_a_private_attribute, R"(
  cls Pv { a: U32 = 3_u32 }
  cls P[cmp p: Pv] { }
  fun f[cmp k: Pv](x: P[k]) -> Void { }

  fun g() -> Void {
    f[Pv()](P[Pv()]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_object_comp_arg_naming_a_private_attribute,
  SppAccessViolationError, R"(
  cls Pv { a: U32 = 3_u32 }
  cls P[cmp p: Pv] { }

  fun g() -> Void {
    let x = P[Pv(a=4_u32)]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_object_comp_arg_of_the_class_holding_it,
  SppCompTimeConstantError, R"(
  cls W[cmp p: Rec] { }
  cls Rec { !public w: W[Rec()] }

  fun g() -> Void {
    let r = Rec()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_char_constant_of_a_class_in_a_type_is_its_value, R"(
  cls Own { }
  sup Own { !public cmp aa: Char = 'p' }
  cls N[cmp n: Char] { }
  fun h(v: N[Own::aa]) -> Void { }

  fun g() -> Void {
    h(N['p']())
    h(N[Own::aa]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_char_constant_of_a_class_in_a_type_another_value,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Own { }
  sup Own { !public cmp aa: Char = 'p' }
  cls N[cmp n: Char] { }
  fun h(v: N[Own::aa]) -> Void { }

  fun g() -> Void {
    h(N['q']())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_object_constant_as_a_function_comp_argument_twice, R"(
  cls Foo { !public a: U32 }
  cls Hol { !public f: Foo }
  cmp k: Foo = Foo(a=1_u32)
  fun f[cmp p: Foo]() -> U32 { ret p.a }
  fun h[cmp p: Hol]() -> U32 { ret p.f.a }

  fun g() -> Void {
    let a = f[k]()
    let b = f[k]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_object_constant_inside_an_object_comp_argument, R"(
  cls Foo { !public a: U32 }
  cls Hol { !public f: Foo }
  cmp k: Foo = Foo(a=1_u32)
  fun f[cmp p: Foo]() -> U32 { ret p.a }
  fun h[cmp p: Hol]() -> U32 { ret p.f.a }

  fun g() -> Void {
    let a = h[Hol(f=k)]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_variable_as_a_function_comp_argument,
  SppCompTimeConstantError, R"(
  cls Foo { !public a: U32 }
  cls B[cmp n: U32] { }
  fun f[cmp p: U32]() -> U32 { ret p }
  fun fs[cmp ..ps: U32]() -> Void { }
  fun ff[cmp p: Foo]() -> Void { }
  fun ft[cmp p: (U32, U32)]() -> Void { }

  fun g() -> Void {
    let x = 5_u32
    f[x]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_variable_as_a_keyword_comp_argument,
  SppCompTimeConstantError, R"(
  cls Foo { !public a: U32 }
  cls B[cmp n: U32] { }
  fun f[cmp p: U32]() -> U32 { ret p }
  fun fs[cmp ..ps: U32]() -> Void { }
  fun ff[cmp p: Foo]() -> Void { }
  fun ft[cmp p: (U32, U32)]() -> Void { }

  fun g() -> Void {
    let x = 5_u32
    f[p=x]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_variable_as_a_type_comp_argument,
  SppCompTimeConstantError, R"(
  cls Foo { !public a: U32 }
  cls B[cmp n: U32] { }
  fun f[cmp p: U32]() -> U32 { ret p }
  fun fs[cmp ..ps: U32]() -> Void { }
  fun ff[cmp p: Foo]() -> Void { }
  fun ft[cmp p: (U32, U32)]() -> Void { }

  fun g() -> Void {
    let x = 5_u32
    let b = B[x]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_variable_as_a_comp_argument_of_a_written_type,
  SppCompTimeConstantError, R"(
  cls Foo { !public a: U32 }
  cls B[cmp n: U32] { }
  fun f[cmp p: U32]() -> U32 { ret p }
  fun fs[cmp ..ps: U32]() -> Void { }
  fun ff[cmp p: Foo]() -> Void { }
  fun ft[cmp p: (U32, U32)]() -> Void { }

  fun g() -> Void {
    let x = 5_u32
    let b: B[x] = B[5_u32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_variable_as_a_comp_pack_element,
  SppCompTimeConstantError, R"(
  cls Foo { !public a: U32 }
  cls B[cmp n: U32] { }
  fun f[cmp p: U32]() -> U32 { ret p }
  fun fs[cmp ..ps: U32]() -> Void { }
  fun ff[cmp p: Foo]() -> Void { }
  fun ft[cmp p: (U32, U32)]() -> Void { }

  fun g() -> Void {
    let x = 5_u32
    fs[1_u32, x]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_variable_as_an_object_comp_argument_attribute,
  SppCompTimeConstantError, R"(
  cls Foo { !public a: U32 }
  cls B[cmp n: U32] { }
  fun f[cmp p: U32]() -> U32 { ret p }
  fun fs[cmp ..ps: U32]() -> Void { }
  fun ff[cmp p: Foo]() -> Void { }
  fun ft[cmp p: (U32, U32)]() -> Void { }

  fun g() -> Void {
    let x = 5_u32
    ff[Foo(a=x)]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_variable_as_a_tuple_comp_argument_element,
  SppCompTimeConstantError, R"(
  cls Foo { !public a: U32 }
  cls B[cmp n: U32] { }
  fun f[cmp p: U32]() -> U32 { ret p }
  fun fs[cmp ..ps: U32]() -> Void { }
  fun ff[cmp p: Foo]() -> Void { }
  fun ft[cmp p: (U32, U32)]() -> Void { }

  fun g() -> Void {
    let x = 5_u32
    ft[(1_u32, x)]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_variable_as_a_parenthesised_comp_argument,
  SppCompTimeConstantError, R"(
  cls Foo { !public a: U32 }
  cls B[cmp n: U32] { }
  fun f[cmp p: U32]() -> U32 { ret p }
  fun fs[cmp ..ps: U32]() -> Void { }
  fun ff[cmp p: Foo]() -> Void { }
  fun ft[cmp p: (U32, U32)]() -> Void { }

  fun g() -> Void {
    let x = 5_u32
    f[(x)]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_variable_as_a_comp_argument_operand,
  SppCompTimeConstantError, R"(
  cls Foo { !public a: U32 }
  cls B[cmp n: U32] { }
  fun f[cmp p: U32]() -> U32 { ret p }
  fun fs[cmp ..ps: U32]() -> Void { }
  fun ff[cmp p: Foo]() -> Void { }
  fun ft[cmp p: (U32, U32)]() -> Void { }

  fun g() -> Void {
    let x = 5_u32
    f[x + 1_u32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_runtime_attribute_as_a_comp_argument,
  SppCompTimeConstantError, R"(
  cls Foo { !public a: U32 }
  cls B[cmp n: U32] { }
  fun f[cmp p: U32]() -> U32 { ret p }
  fun fs[cmp ..ps: U32]() -> Void { }
  fun ff[cmp p: Foo]() -> Void { }
  fun ft[cmp p: (U32, U32)]() -> Void { }

  fun g() -> Void {
    let o = Foo(a=5_u32)
    f[o.a]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericArgumentComp,
  test_invalid_function_parameter_as_a_comp_argument,
  SppCompTimeConstantError, R"(
  cls Foo { !public a: U32 }
  cls B[cmp n: U32] { }
  fun f[cmp p: U32]() -> U32 { ret p }
  fun fs[cmp ..ps: U32]() -> Void { }
  fun ff[cmp p: Foo]() -> Void { }
  fun ft[cmp p: (U32, U32)]() -> Void { }

  fun g(x: U32) -> U32 { ret f[x]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_comp_names_as_a_function_comp_argument, R"(
  cls Foo { !public a: U32 }
  cls B[cmp n: U32] { }
  fun f[cmp p: U32]() -> U32 { ret p }
  fun fs[cmp ..ps: U32]() -> Void { }
  fun ff[cmp p: Foo]() -> Void { }
  fun ft[cmp p: (U32, U32)]() -> Void { }
  cmp k: U32 = 4_u32

  fun g[cmp n: U32]() -> U32 {
    ret f[n]() + f[n + k]() + f[k]()
  }

  fun h() -> Void { let a = g[3_u32]() }
)");

// A type in a signature or an attribute is resolved before it can be checked,
// and is checked once, later: each of these is only found by that check.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCheckedOnce,
  test_invalid_computed_value_type_in_a_signature,
  SppTypeMismatchError, R"(
  cmp fun own(k: U8) -> U8 { ret k }
  cls Box[cmp n: U32] { }
  fun f(b: Box[n=own(3_u8)]) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCheckedOnce,
  test_invalid_computed_value_type_in_an_attribute,
  SppTypeMismatchError, R"(
  cmp fun own(k: U8) -> U8 { ret k }
  cls Box[cmp n: U32] { }
  cls H { b: Box[n=own(3_u8)] }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCheckedOnce,
  test_invalid_constraint_in_a_nested_argument_of_a_signature,
  SppGenericConstraintError, R"(
  cls I { }
  cls Box[T: Copy] { }
  cls W[T] { }
  fun f(b: W[Box[I]]) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCheckedOnce,
  test_invalid_borrow_in_a_nested_argument_of_a_signature,
  SppSecondClassBorrowViolationError, R"(
  cls A[T] { }
  cls B[T] { }
  fun f(a: B[A[&Str]]) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCheckedOnce,
  test_invalid_borrow_through_an_alias_in_a_signature,
  SppSecondClassBorrowViolationError, R"(
  cls A[T] { }
  type X[T] = A[T]
  fun f(a: X[&Str]) -> Void { }
)");

// Open bug 165: a zero type named alone is read as a type argument, though the parameter it is for is a comp one.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  DISABLED_test_valid_zero_type_by_position, R"(
  !zero_type cls Red { }
  sup Red ext Copy { }
  cls Box[cmp k: Red] { }
  fun f[cmp k: Red]() -> Void { }
  fun h[T, cmp k: Red]() -> Void { }
  fun g() -> Void {
    f[Red]()
    h[U32, Red]()
    let b = Box[Red]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  DISABLED_test_valid_none_by_position, R"(
  fun f[cmp k: Opt[U32]]() -> Void { }
  fun g() -> Void { f[None]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericArgumentComp,
  test_valid_zero_type_by_keyword, R"(
  !zero_type cls Red { }
  sup Red ext Copy { }
  fun f[cmp k: Red]() -> Void { }
  fun h[cmp k: Opt[U32]]() -> Void { }
  fun g() -> Void {
    f[k=Red]()
    h[k=None]()
  }
)");

// What a block in a comp value declares with "type" stands for what it names:
// a parameter there is one the value names.
#define BLOCK_TYPE_DECLS R"(
  cls Box[cmp n: U32] { }
  cls A { }
  cls W[cmp k: U32] { }
  sup [cmp k: U32] W[k] { !public cmp size: U32 = k }
  cls P[T, cmp k: U32] { }
  sup [T, cmp k: U32] P[T, k] { !public cmp size: U32 = k }
)"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementInCompValue,
  test_valid_target_names_a_parameter, BLOCK_TYPE_DECLS R"(
  fun f[cmp k: U32](b: Box[{ type X = W[k]
    X::size }]) -> Void { }
  fun g() -> Void { f[7_u32](Box[7_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementInCompValue,
  test_valid_target_is_another_block_type, BLOCK_TYPE_DECLS R"(
  fun f[cmp k: U32](b: Box[{ type X = W[k]
    type Y = X
    Y::size }]) -> Void { }
  fun g() -> Void { f[7_u32](Box[7_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementInCompValue,
  test_valid_type_made_from_the_name_and_a_parameter, BLOCK_TYPE_DECLS R"(
  fun f[cmp k: U32](b: Box[{ type X = A
    P[X, k]::size }]) -> Void { }
  fun g() -> Void { f[7_u32](Box[7_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementInCompValue,
  test_valid_target_with_its_own_parameter_and_an_outer_one, BLOCK_TYPE_DECLS R"(
  fun f[cmp k: U32](b: Box[{ type X[T] = P[T, k]
    X[A]::size }]) -> Void { }
  fun g() -> Void { f[7_u32](Box[7_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementInCompValue,
  test_valid_forwarded_for_the_same_parameter, BLOCK_TYPE_DECLS R"(
  fun f[cmp k: U32](b: Box[{ type X = W[k]
    X::size }]) -> Void { }
  fun g[cmp k: U32, cmp j: U32](b: Box[{ type X = W[j]
    X::size }]) -> Void { f[j](b) }
  fun h() -> Void { g[1_u32, 2_u32](Box[2_u32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementInCompValue,
  test_invalid_forwarded_for_another_parameter,
  SppFunctionCallNoValidSignaturesError, BLOCK_TYPE_DECLS R"(
  fun f[cmp k: U32](b: Box[{ type X = W[k]
    X::size }]) -> Void { }
  fun g[cmp k: U32, cmp j: U32](b: Box[{ type X = W[j]
    X::size }]) -> Void { f[k](b) }
  fun h() -> Void { g[1_u32, 2_u32](Box[2_u32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementInCompValue,
  test_invalid_argument_of_another_value,
  SppFunctionCallNoValidSignaturesError, BLOCK_TYPE_DECLS R"(
  fun f[cmp k: U32](b: Box[{ type X = W[k]
    X::size }]) -> Void { }
  fun g() -> Void { f[7_u32](Box[8_u32]()) }
)");

#undef BLOCK_TYPE_DECLS

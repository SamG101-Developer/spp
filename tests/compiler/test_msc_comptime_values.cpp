#include "test_macros.hpp"

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_literal, R"(
  cmp a: S32 = 42
  cmp b: U64 = 7_u64
)", {"a", "42_s32"}, {"b", "7_u64"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_float_literal, R"(
  cmp a: F32 = 1.5
  cmp b: F64 = 2.25_f64
)", {"a", "1.5_f32"}, {"b", "2.25_f64"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_byte_and_string_literal, R"(
  cmp a: U8 = b'x'
  cmp b: &StrView = "hi"
)", {"a", "b'x'"}, {"b", "\"hi\""});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_arithmetic, R"(
  cmp a: S32 = 6 * 7
  cmp b: S32 = 10 - 4
)", {"a", "42_s32"}, {"b", "6_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_operator_precedence, R"(
  cmp a: S32 = 2 + 3 * 4
  cmp b: S32 = (2 + 3) * 4
)", {"a", "14_s32"}, {"b", "20_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_boolean_expression, R"(
  cmp a: Bool = 1 < 2
  cmp b: Bool = 2 < 1
  cmp c: Bool = 1 < 2 and 3 > 4
)", {"a", "true"}, {"b", "false"}, {"c", "false"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_keyword_not_postfix, R"(
  cmp a: Bool = (1 < 2).not
  cmp b: Bool = (1 > 2).not
)", {"a", "false"}, {"b", "true"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_array_literal, R"(
  cmp a: Arr[S32, 3_uz] = [1, 2, 3]
)", {"a", "[1_s32, 2_s32, 3_s32]"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_tuple_literal_and_element_access, R"(
  cmp a: (S32, Bool) = (7, true)
  cmp b: S32 = a.0
  cmp c: Bool = a.1
)", {"a", "(7_s32, true)"}, {"b", "7_s32"}, {"c", "true"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_object_initializer_and_attribute_access, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  cmp p: Point = Point(x=3, y=4)
  cmp a: S32 = p.x
  cmp b: S32 = p.y
  cmp c: S32 = Point(x=1, y=2).y
)", {"a", "3_s32"}, {"b", "4_s32"}, {"c", "2_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_chain_of_references, R"(
  cmp a: S32 = 1
  cmp b: S32 = a + 1
  cmp c: S32 = b + a
  cmp d: S32 = c * b
)", {"a", "1_s32"}, {"b", "2_s32"}, {"c", "3_s32"}, {"d", "6_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_composite_referencing_another_constant, R"(
  cmp a: S32 = 7
  cmp arr: Arr[S32, 2_uz] = [a, a]
  cmp tup: (S32, S32) = (a, 2)
)", {"arr", "[7_s32, 7_s32]"}, {"tup", "(7_s32, 2_s32)"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_function_call, R"(
  cmp fun double(x: S32) -> S32 { ret x * 2 }
  cmp a: S32 = double(21)
)", {"a", "42_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_function_call_keyword_arguments, R"(
  cmp fun sub(a: S32, b: S32) -> S32 { ret a - b }
  cmp in_order: S32 = sub(a=10, b=1)
  cmp reordered: S32 = sub(b=1, a=10)
)", {"in_order", "9_s32"}, {"reordered", "9_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_function_call_default_parameter, R"(
  cmp fun add(a: S32, b: S32 = 5) -> S32 { ret a + b }
  cmp defaulted: S32 = add(1)
  cmp given: S32 = add(1, 100)
)", {"defaulted", "6_s32"}, {"given", "101_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_let_statements, R"(
  cmp fun f(n: S32) -> S32 {
    let a = n + 1
    let b = a * 2
    ret b
  }

  cmp a: S32 = f(3)
)", {"a", "8_s32"});

// A "let" whose value has a scope of its own: the value is resolved once, by the "let" (resolving it again in the
// binding walked its scopes twice, and crashed).
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_let_statement_with_block_value, R"(
  cmp fun f(n: S32) -> S32 {
    let a = { n + 1 }
    let b = { a * 2 }
    ret b
  }

  cmp a: S32 = f(3)
)", {"a", "8_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_let_statement_with_nested_block_values, R"(
  cmp fun g(n: S32) -> S32 {
    let a = {
      let t = { n + 1 }
      t * 3
    }
    let b = { { a } }
    ret b
  }

  cmp a: S32 = g(3)
)", {"a", "12_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_case_boolean_form_with_return, R"(
  cmp fun f(n: S32) -> S32 {
    case n < 5 { ret 111 }
    ret 222
  }

  cmp taken: S32 = f(1)
  cmp not_taken: S32 = f(9)
)", {"taken", "111_s32"}, {"not_taken", "222_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_case_of_literal_patterns, R"(
  cmp fun pick(n: S32) -> S32 {
    ret case n of {
      == 1 { 10 }
      == 2 { 20 }
      else { 30 }
    }
  }

  cmp first: S32 = pick(1)
  cmp second: S32 = pick(2)
  cmp fallback: S32 = pick(9)
)", {"first", "10_s32"}, {"second", "20_s32"}, {"fallback", "30_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_case_of_tuple_destructure, R"(
  cmp fun pick(t: (S32, S32)) -> S32 {
    ret case t of {
      is (1, y) { y }
      else { 0 }
    }
  }

  cmp matched: S32 = pick((1, 5))
  cmp unmatched: S32 = pick((2, 5))
)", {"matched", "5_s32"}, {"unmatched", "0_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_let_tuple_destructure, R"(
  cmp fun f(t: (S32, S32)) -> S32 {
    let (a, b) = t
    ret a + b
  }

  cmp a: S32 = f((3, 4))
)", {"a", "7_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_let_object_destructure, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  cmp fun f(p: Point) -> S32 {
    let Point(x, y) = p
    ret x * y
  }

  cmp a: S32 = f(Point(x=3, y=4))
)", {"a", "12_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_let_array_destructure, R"(
  cmp fun f(a: Arr[S32, 3_uz]) -> S32 {
    let [p, q, r] = a
    ret p + q + r
  }

  cmp a: S32 = f([1, 2, 3])
)", {"a", "6_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_case_of_object_destructure, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  cmp fun f(p: Point) -> S32 {
    ret case p of {
      is Point(x=1, y) { y }
      is Point(x, y) { x + y }
    }
  }

  cmp matched: S32 = f(Point(x=1, y=5))
  cmp fallthrough: S32 = f(Point(x=2, y=5))
)", {"matched", "5_s32"}, {"fallthrough", "7_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_case_of_array_destructure, R"(
  cmp fun f(a: Arr[S32, 3_uz]) -> S32 {
    ret case a of {
      is [1, b, c] { b + c }
      is [p, q, r] { p * q * r }
    }
  }

  cmp matched: S32 = f([1, 2, 3])
  cmp fallthrough: S32 = f([2, 3, 4])
)", {"matched", "5_s32"}, {"fallthrough", "24_s32"});

// A variant's pattern at compile time: its tag is checked before it binds, and the binding reads the subject narrowed
// to the member (which once had no comptime value, the narrowing being copied before the subject had one).
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_case_of_variant_checks_the_tag, R"(
  cmp fun f(x: Res[S32, Bool]) -> S32 {
    ret case x of {
      is Pass[S32](val) { val }
      is Fail[Bool](err) { 0 }
    }
  }

  cmp passed: S32 = f(Pass[S32](val=4))
  cmp failed: S32 = f(Fail[Bool](err=true))
)", {"passed", "4_s32"}, {"failed", "0_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_case_of_variant_with_a_literal_in_its_payload, R"(
  cmp fun f(x: Opt[S32]) -> S32 {
    ret case x of {
      is Some[S32](val=5) { 1 }
      is Some[S32](val) { 2 }
      else { 3 }
    }
  }

  cmp five: S32 = f(Some[S32](val=5))
  cmp six: S32 = f(Some[S32](val=6))
)", {"five", "1_s32"}, {"six", "2_s32"});

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_loop_in_comptime_function,
  SppInvalidCompTimeOperationError, R"(
  cmp fun f(n: S32) -> S32 {
    let mut acc = 0
    let mut i = 0
    loop i < n {
      acc = acc + i
      i = i + 1
    }
    ret acc
  }

  cmp a: S32 = f(5)
)");

// Indexing resolves through the "index_ref" coroutine, which is not a comp-time operation.
// Todo: This needs to change, because ofc it is obvious it can work.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_array_index_in_comptime,
  SppCompTimeConstantError, R"(
  cmp arr: Arr[S32, 3_uz] = [10, 20, 30]
  cmp a: S32 = arr[1_uz]@
)");

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_recursive_function_call, R"(
  cmp fun fib(n: U64) -> U64 {
    case n < 2_u64 { ret n }
    ret fib(n - 1_u64) + fib(n - 2_u64)
  }

  cmp base: U64 = fib(1_u64)
  cmp small: U64 = fib(3_u64)
  cmp a: U64 = fib(10_u64)
)", {"base", "1_u64"}, {"small", "2_u64"}, {"a", "55_u64"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_recursive_function_call_with_locals, R"(
  cmp fun sum_to(n: S32) -> S32 {
    let doubled = n * 2
    case n < 1 { ret 0 }
    ret sum_to(n - 1) + doubled
  }

  cmp a: S32 = sum_to(4)
)", {"a", "20_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_recursive_fibonacci_accumulator, R"(
  cmp fun fib_acc(n: U64, a: U64, b: U64) -> U64 {
    case n == 0_u64 { ret a }
    ret fib_acc(n - 1_u64, b, a + b)
  }

  cmp fib50: U64 = fib_acc(50_u64, 0_u64, 1_u64)
  cmp fib90: U64 = fib_acc(90_u64, 0_u64, 1_u64)
)", {"fib50", "12586269025_u64"}, {"fib90", "2880067194370816120_u64"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_case_expression_as_module_level_value, R"(
  cmp a: S32 = case 1 of {
    == 1 { 10 }
    else { 30 }
  }
)", {"a", "10_s32"});

// A variadic parameter's elements are read off the pack in the template (typed as its element) and off the tuple in
// each instantiation.
// FIXED
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_variadic_parameter_elements, R"(
  cmp fun sum3(..xs: S32) -> S32 { ret xs.0 + xs.1 + xs.2 }
  cmp a: S32 = sum3(1, 2, 3)
)", {"a", "6_s32"});

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_overflow_from_addition,
  SppIntegerOutOfBoundsError, R"(
  cmp x: S32 = 2000000000
  cmp y: S32 = 2000000000
  cmp z: S32 = x + y
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_overflow_from_addition_unsigned,
  SppIntegerOutOfBoundsError, R"(
  cmp a: U8 = 200_u8 + 100_u8
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_overflow_from_addition_signed_upper_bound,
  SppIntegerOutOfBoundsError, R"(
  cmp a: S8 = 127_s8 + 1_s8
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_underflow_from_subtraction_unsigned,
  SppIntegerOutOfBoundsError, R"(
  cmp a: U8 = 0_u8 - 1_u8
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_overflow_from_multiplication,
  SppIntegerOutOfBoundsError, R"(
  cmp a: S8 = 100_s8 * 2_s8
)");

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_negative_arithmetic_results, R"(
  cmp a: S32 = 5 - 7
  cmp b: S32 = 3 * 0 - 4
  cmp c: S32 = -2147483648
)", {"a", "-2_s32"}, {"b", "-4_s32"}, {"c", "-2147483648_s32"});

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_minimum_via_unrepresentable_intermediate,
  SppIntegerOutOfBoundsError, R"(
  cmp c: S32 = 0 - 2147483648
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_integer_overflow_from_addition,
  SppIntegerOutOfBoundsError, R"(
  cmp x: S32 = 2000000000
  cmp y: S32 = 2000000000
  cmp z: S32 = x + y
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_integer_overflow_unsigned,
  SppIntegerOutOfBoundsError, R"(
  cmp a: U8 = 200_u8 + 100_u8
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_integer_overflow_signed_upper_bound,
  SppIntegerOutOfBoundsError, R"(
  cmp a: S8 = 127_s8 + 1_s8
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_integer_underflow_unsigned,
  SppIntegerOutOfBoundsError, R"(
  cmp a: U8 = 0_u8 - 1_u8
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_integer_overflow_from_multiplication,
  SppIntegerOutOfBoundsError, R"(
  cmp a: S8 = 100_s8 * 2_s8
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_float_overflow_from_addition,
  SppFloatNotFiniteError, R"(
  cmp a: F32 = 300000000000000000000000000000000000000.0 + 300000000000000000000000000000000000000.0
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_float_overflow_from_multiplication,
  SppFloatNotFiniteError, R"(
  cmp a: F64 = 100000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000.0_f64 * 100000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000.0_f64
)");

// 0 / 0 and x % 0 are NaNs (invalid operations), as at run time, not divisions by zero.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_float_zero_over_zero,
  SppFloatNotFiniteError, R"(
  cmp a: F64 = 0.0_f64 / 0.0_f64
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_float_remainder_by_zero,
  SppFloatNotFiniteError, R"(
  cmp a: F64 = 5.0_f64 % 0.0_f64
)");

// The IEEE forms make a NaN or an infinity on purpose, at run time only: no compile-time float is non-finite.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_float_ieee_division_by_zero,
  SppFloatNotFiniteError, R"(
  cmp a: F64 = 1.0_f64.div_ieee(0.0_f64)
)");

// A generic "cmp fun" reading "Self::zero()" folds with "Self" as the type it was called on (open-bugs #64).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_float_nan_constant,
  SppFloatNotFiniteError, R"(
  cmp a: F64 = F64::nan()
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_float_infinity_constant,
  SppFloatNotFiniteError, R"(
  cmp a: F32 = F32::inf()
)");

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_generic_self_calls_fold_per_type, R"(
  cmp a: F16 = F16::one().add(F16::one())
  cmp b: F64 = F64::neg_one()
  cmp c: S32 = S32::zero().add(S32::one())
)", {"a", "2.0_f16"}, {"b", "-1.0_f64"}, {"c", "1_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_negative_integer_results, R"(
  cmp a: S32 = 5 - 7
  cmp b: S32 = 3 * 0 - 4
  cmp c: S32 = 0 - 7 / 2
)", {"a", "-2_s32"}, {"b", "-4_s32"}, {"c", "-3_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_float_arithmetic, R"(
  cmp a: F32 = 1.5 + 2.25
  cmp b: F32 = 1.5 - 2.25
  cmp c: F32 = 2.0 * 3.5
  cmp d: F64 = 1.0_f64 / 4.0_f64
)", {"a", "3.75_f32"}, {"b", "-0.75_f32"}, {"c", "7.0_f32"}, {"d", "0.25_f64"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_float_rounding, R"(
  cmp half_up: F64 = 2.5_f64.round()
  cmp below_half: F64 = 2.4_f64.round()
  cmp negative_half: F64 = (-2.5_f64).round()
  cmp truncated: F64 = 2.7_f64.trunc()
  cmp ceiled: F64 = 2.2_f64.ceil()
  cmp floored: F64 = 2.7_f64.floor()
)", {"half_up", "3.0_f64"}, {"below_half", "2.0_f64"}, {"negative_half", "-3.0_f64"}, {"truncated", "2.0_f64"},
  {"ceiled", "3.0_f64"}, {"floored", "2.0_f64"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_attribute_assignment, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  sup Point ext Copy { }

  cmp fun set_x() -> S32 {
    let mut p = Point(x=3, y=4)
    p.x = 10
    ret p.x + p.y
  }

  cmp a: S32 = set_x()
)", {"a", "14_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_nested_attribute_assignment, R"(
  cls Inner {
    !public a: S32
    !public b: S32
  }

  cls Outer {
    !public inner: Inner
    !public c: S32
  }

  sup Inner ext Copy { }
  sup Outer ext Copy { }

  cmp fun set_inner_a() -> S32 {
    let mut o = Outer(inner=Inner(a=1, b=2), c=3)
    o.inner.a = 10
    ret o.inner.a + o.inner.b + o.c
  }

  cmp a: S32 = set_inner_a()
)", {"a", "15_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_swap_variables, R"(
  cmp fun swap() -> S32 {
    let mut a = 1
    let mut b = 2
    a, b = b, a
    ret a * 10 + b
  }

  cmp a: S32 = swap()
)", {"a", "21_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_swap_attributes, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  sup Point ext Copy { }

  cmp fun swap() -> S32 {
    let mut p = Point(x=1, y=2)
    p.x, p.y = p.y, p.x
    ret p.x * 10 + p.y
  }

  cmp a: S32 = swap()
)", {"a", "21_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_integer_division_and_bitwise, R"(
  cmp band: S32 = 12 & 10
  cmp bior: S32 = 12 | 10
  cmp bxor: S32 = 12 ^ 10
  cmp div: S32 = 7 / 2
  cmp rem: S32 = 7 % 2
)", {"band", "8_s32"}, {"bior", "14_s32"}, {"bxor", "6_s32"}, {"div", "3_s32"}, {"rem", "1_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_bool_equality_and_bitwise, R"(
  cmp eq: Bool = true == false
  cmp ne: Bool = true != false
  cmp band: Bool = true & false
  cmp bior: Bool = true | false
  cmp bxor: Bool = true ^ true
)", {"eq", "false"}, {"ne", "true"}, {"band", "false"}, {"bior", "true"}, {"bxor", "false"});

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_integer_division_by_zero,
  SppDivisionByZeroError, R"(
  cmp a: S32 = 7 / 0
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_integer_remainder_by_zero,
  SppDivisionByZeroError, R"(
  cmp a: S32 = 7 % 0
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_float_division_by_zero,
  SppDivisionByZeroError, R"(
  cmp a: F32 = 7.0 / 0.0
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_division_by_zero_constant,
  SppDivisionByZeroError, R"(
  cmp d: S32 = 0
  cmp a: S32 = 7 / d
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_division_overflow,
  SppIntegerOutOfBoundsError, R"(
  cmp m: S32 = 0 - 2147483648
  cmp a: S32 = m / (0 - 1)
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_shift_left_by_type_width,
  SppShiftAmountOutOfBoundsError, R"(
  cmp a: S32 = 1 << 32_u32
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_shift_left_beyond_type_width,
  SppShiftAmountOutOfBoundsError, R"(
  cmp a: S32 = 1 << 100_u32
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_shift_right_beyond_type_width,
  SppShiftAmountOutOfBoundsError, R"(
  cmp a: S32 = 256 >> 40_u32
)");

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_shifts_within_type_width, R"(
  cmp a: S32 = 1 << 4_u32
  cmp b: S32 = 1 << 31_u32
  cmp c: S32 = 256 >> 4_u32
)", {"a", "16_s32"}, {"b", "-2147483648_s32"}, {"c", "16_s32"});

// Unbounded recursion in a "cmp fun" overflows the compiler's own stack.
// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_unbounded_recursion,
  SppInvalidCompTimeOperationError, R"(
  cmp fun rec(x: S32) -> S32 { ret rec(x) }
  cmp a: S32 = rec(1)
)");

// Comparing byte literals at compile time crashed with "std::bad_cast" (a runtime comparison is fine).
// FIXED
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_byte_literal_comparison, R"(
  cmp a: Bool = b'a' == 97_u8
  cmp b: Bool = b'a' == b'b'
)", {"a", "true"}, {"b", "false"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_integer_intrinsics_from_std_methods, R"(
  cmp neg: S32 = (5).neg()
  cmp ne: Bool = 3 != 4
  cmp le: Bool = 4 <= 4
  cmp ge: Bool = 3 >= 4
  cmp mx: S32 = (3).max(9)
  cmp mn: S32 = (3).min(9)
  cmp ord_lt: S32 = (3).ord(&9)
  cmp ord_eq: S32 = (9).ord(&9)
  cmp ord_gt: S32 = (10).ord(&9)
  cmp bnot: S32 = (5).bit_not()
)", {"neg", "-5_s32"}, {"ne", "true"}, {"le", "true"}, {"ge", "false"}, {"mx", "9_s32"}, {"mn", "3_s32"},
  {"ord_lt", "-1_s32"}, {"ord_eq", "0_s32"}, {"ord_gt", "1_s32"}, {"bnot", "-6_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_float_comparisons_and_intrinsics, R"(
  cmp eq: Bool = 1.5_f64 == 1.5_f64
  cmp ne: Bool = 1.5_f64 != 2.5_f64
  cmp lt: Bool = 1.5_f64 < 2.5_f64
  cmp le: Bool = 1.5_f64 <= 1.5_f64
  cmp gt: Bool = 1.5_f64 > 2.5_f64
  cmp ge: Bool = 1.5_f64 >= 2.5_f64
  cmp rem: F64 = 7.5_f64 % 2.0_f64
  cmp neg: F64 = (2.5_f64).neg()
  cmp abs: F64 = (-2.5_f64).abs()
  cmp mx: F64 = (2.5_f64).max(3.5_f64)
  cmp mn: F64 = (2.5_f64).min(3.5_f64)
)", {"eq", "true"}, {"ne", "true"}, {"lt", "true"}, {"le", "true"}, {"gt", "false"}, {"ge", "false"},
  {"rem", "1.5_f64"}, {"neg", "-2.5_f64"}, {"abs", "2.5_f64"}, {"mx", "3.5_f64"}, {"mn", "2.5_f64"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_size_of_and_align_of, R"(
  cmp sz: USize = std::mem::ops::size_of[U64]()
  cmp al: USize = std::mem::ops::align_of[U32]()
)", {"sz", "8_uz"}, {"al", "4_uz"});

// A raw pointer has no fields, but is lowered to a bare llvm pointer, so it measures as one ("IsTypePointer"); a class
// holding one, as shield's handles do, is not zero-sized.
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_size_of_a_raw_pointer_and_a_class_holding_one, R"(
  cls Holder { !public p: std::cffi::CVoidPtr }
  cls Generic[T] { !public p: std::cffi::CVoidPtr }
  cmp ptr: USize = std::mem::ops::size_of[std::cffi::CVoidPtr]()
  cmp held: USize = std::mem::ops::size_of[Holder]()
  cmp generic: USize = std::mem::ops::size_of[Generic[U8]]()
  cmp al: USize = std::mem::ops::align_of[Holder]()
)", {"ptr", "8_uz"}, {"held", "8_uz"}, {"generic", "8_uz"}, {"al", "8_uz"});

// Which of std's constants the target's "!cfg" selects.
#if SPP_PLATFORM_WINDOWS
constexpr auto kPathMax = "260_uz";
#elif SPP_PLATFORM_MACOS
constexpr auto kPathMax = "1024_uz";
#else
constexpr auto kPathMax = "4096_uz";
#endif

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_reassignment_namespace_constant_chains_and_pointer_sized_shift, R"(
  cmp fun twice(n: S32) -> S32 {
    let mut x = n
    x = x * 2
    ret x
  }

  cmp a: S32 = twice(21)
  cmp p: USize = std::fs::path::path_max
  cmp chained: Bool = 1 < 2 < 3
  cmp chained_false: Bool = 3 < 2 < 4
  cmp and_short: Bool = 2 < 1 and 1 < 2
  cmp or_short: Bool = 1 < 2 or 2 < 1
  cmp shl: USize = 1_uz << 4_u32
)", {"a", "42_s32"}, {"p", kPathMax}, {"chained", "true"}, {"chained_false", "false"}, {"and_short", "false"},
  {"or_short", "true"}, {"shl", "16_uz"});

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_shift_of_pointer_sized_integer_by_its_width,
  SppShiftAmountOutOfBoundsError, R"(
  cmp a: USize = 1_uz << 64_u32
)");

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_repeated_array_literal, R"(
  cmp a: Arr[S32, 3_uz] = [7; 3_uz]
)", {"a", "[7_s32; 3_uz]"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_integer_compound_assignment, R"(
  cmp fun compound(n: S32) -> S32 {
    let mut x = n
    x += 3
    x -= 1
    x *= 4
    x /= 2
    x %= 7
    ret x
  }

  cmp a: S32 = compound(5)
)", {"a", "0_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_integer_bitwise_compound_assignment, R"(
  cmp fun bits(n: U32) -> U32 {
    let mut x = n
    x <<= 4_u32
    x >>= 1_u32
    x |= 1_u32
    x &= 13_u32
    x ^= 6_u32
    ret x
  }

  cmp a: U32 = bits(3_u32)
)", {"a", "15_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_bit_not_assign, R"(
  cmp fun flip(n: S32) -> S32 {
    let mut x = n
    x.bit_not_assign()
    ret x
  }

  cmp a: S32 = flip(5)
)", {"a", "-6_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_float_compound_assignment, R"(
  cmp fun floats(n: F64) -> F64 {
    let mut x = n
    x += 1.5_f64
    x -= 0.5_f64
    x *= 3.0_f64
    x /= 2.0_f64
    x %= 4.0_f64
    ret x
  }

  cmp a: F64 = floats(2.0_f64)
)", {"a", "0.5_f64"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_unsigned_bit_not, R"(
  cmp a: U32 = (15_u32).bit_not()
)", {"a", "4294967280_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_numeric_type_constants, R"(
  cmp a: S32 = S32::zero()
  cmp b: S32 = S32::one()
  cmp c: S32 = S32::neg_one()
  cmp d: U8 = U8::one()
  cmp e: F32 = F32::zero()
  cmp f: F32 = F32::one()
  cmp g: F32 = F32::neg_one()
)", {"a", "0_s32"}, {"b", "1_s32"}, {"c", "-1_s32"}, {"d", "1_u8"}, {"e", "0.0_f32"}, {"f", "1.0_f32"},
  {"g", "-1.0_f32"});

// A comptime call reads its comp generics as the call bound them.
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_comp_generic_argument_in_call, R"(
  cmp fun get[cmp n: S32]() -> S32 { ret n }
  cmp a: S32 = get[5]()
)", {"a", "5_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_case_of_object_destructure_with_a_guard, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  cmp fun f(p: Point) -> S32 {
    ret case p of {
      is Point(x, y) and x == 1 { y }
      is Point(x, y) { x + y }
    }
  }

  cmp guarded: S32 = f(Point(x=1, y=5))
  cmp unguarded: S32 = f(Point(x=2, y=5))
)", {"guarded", "5_s32"}, {"unguarded", "7_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_case_with_guards_in_a_module_constant, R"(
  cmp a: S32 = case (1, 2) of {
    is (x, y) and x == 2 { 10 }
    is (x, y) and y == 2 { 20 }
    else { 30 }
  }
)", {"a", "20_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_let_object_destructure_with_aliases, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  cmp fun f(p: Point) -> S32 {
    let Point(x as a, y as b) = p
    let c = a * 10 + b
    ret c
  }

  cmp a: S32 = f(Point(x=1, y=2))
)", {"a", "12_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_valueless_return_in_a_comptime_call, R"(
  cmp fun g(n: S32) -> Void {
    ret
  }

  cmp fun f(n: S32) -> S32 {
    g(n)
    ret n
  }

  cmp a: S32 = f(1)
)", {"a", "1_s32"});

// A comptime "x is <pattern>" folds, matching or not: the call reads the parameter "x", not the "x" the "is" narrows.
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_is_expression_on_a_variant, R"(
  cmp fun f(x: Res[S32, Bool]) -> Bool {
    ret x is Pass[S32](..)
  }

  cmp passed: Bool = f(Pass[S32](val=4))
  cmp failed: Bool = f(Fail[Bool](err=true))
)", {"passed", "true"}, {"failed", "false"});

// A three-way comparison is an "S32" whatever its operands are: "-1" from an unsigned pair, and from a narrow one.
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_three_way_comparison_is_s32, R"(
  cmp u: S32 = std::intrinsics::ucmp(&0_u8, &1_u8)
  cmp s: S32 = std::intrinsics::scmp(&-5_s8, &3_s8)
  cmp w: S32 = std::intrinsics::ucmp(&2_u256, &1_u256)
)", {"u", "-1_s32"}, {"s", "-1_s32"}, {"w", "1_s32"});

// A right shift is logical, as at run time: a negative value's sign bit moves down too.
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_right_shift_of_a_negative_value_is_logical, R"(
  cmp a: S32 = std::intrinsics::bit_shr(-8_s32, 1_u32)
  cmp b: S8 = std::intrinsics::bit_shr(-1_s8, 7_u32)
)", {"a", "2147483644_s32"}, {"b", "1_s8"});

// A float folds in its type's format, as at run time: "0.1" is the float nearest it, a result is rounded (and
// "max + 1.0" rounds back to "max"), and a zero keeps its sign. A result is written with the fewest digits that read
// back to it, but an integer exactly.
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_float_folding_is_ieee, R"(
  cmp a: F64 = 0.1_f64 * 3.0_f64
  cmp b: F64 = std::intrinsics::float_neg(0.0_f64)
  cmp c: F64 = std::intrinsics::float_max_val[F64]() + 1.0_f64
)", {"a", "0.30000000000000004_f64"}, {"b", "-0.0_f64"},
  {"c", "179769313486231570814527423731704356798070567525844996598917476803157260780028538760589558632766878171540458953514382464234321326889464182768467546703537516986049910576551282076245490090389328944075868508455133942304583236903222948165808559332123348274797826204144723168738177180919299881250404026184124858368.0_f64"});

// Comp generics given by keyword, used in an expression, and passed on to another comptime call.
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_comp_generics_in_comptime_calls, R"(
  cmp fun get[cmp n: S32]() -> S32 { ret n }
  cmp fun twice[cmp n: S32]() -> S32 { ret n * 2 }
  cmp fun outer[cmp m: S32]() -> S32 { ret get[m]() + 1 }
  cmp a: S32 = get[n=7]()
  cmp b: S32 = twice[21]()
  cmp c: S32 = outer[4]()
)", {"a", "7_s32"}, {"b", "42_s32"}, {"c", "5_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_array_literal_in_a_function_body_is_evaluated_per_call, R"(
  cmp fun f(x: S32) -> [S32; 2_uz] { ret [x, x] }
  cmp a: [S32; 2_uz] = f(1)
  cmp b: [S32; 2_uz] = f(2)
)", {"a", "[1_s32, 1_s32]"}, {"b", "[2_s32, 2_s32]"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_tuple_literal_in_a_function_body_is_evaluated_per_call, R"(
  cmp fun f(x: S32) -> (S32, S32) { ret (x, x + 1) }
  cmp a: (S32, S32) = f(1)
  cmp b: (S32, S32) = f(5)
)", {"a", "(1_s32, 2_s32)"}, {"b", "(5_s32, 6_s32)"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_repeated_array_literal_in_a_function_body_is_evaluated_per_call, R"(
  cmp fun f(x: S32) -> [S32; 3_uz] { ret [x; 3_uz] }
  cmp a: [S32; 3_uz] = f(1)
  cmp b: [S32; 3_uz] = f(4)
)", {"a", "[1_s32; 3_uz]"}, {"b", "[4_s32; 3_uz]"});

// A "Void" call's value is "Void()", whatever its body last left: nothing (an empty body, a bare "ret"), or another
// call's result.
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_void_call_with_an_empty_body, R"(
  cmp fun v() -> Void { }
  cmp k: (Void, S32) = (v(), 1_s32)
)", {"k", "(std::void::Void(), 1_s32)"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_void_call_with_a_bare_ret, R"(
  cmp fun v() -> Void { ret }
  cmp k: (Void, S32) = (v(), 1_s32)
)", {"k", "(std::void::Void(), 1_s32)"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_void_call_ignores_its_last_statement, R"(
  cmp fun w() -> S32 { ret 5_s32 }
  cmp fun v() -> Void { w() }
  cmp k: (Void, S32) = (v(), 1_s32)
)", {"k", "(std::void::Void(), 1_s32)"});

// A "Void" block's value is "Void()" too: an empty one, and a "case" branch's (which left the pattern's "true").
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_void_block_is_the_void_value, R"(
  cmp k: (Void, S32) = ({ }, 1_s32)
)", {"k", "(std::void::Void(), 1_s32)"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_void_case_is_the_void_value, R"(
  cmp k: (Void, S32) = (case true { } else { }, 1_s32)
)", {"k", "(std::void::Void(), 1_s32)"});

// A fold, and a call spreading a pack, choose no overload themselves: refused, where reading it crashed (open-bugs #72).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_call_fold_in_a_constant,
  SppCompTimeConstantError, R"(
  cmp fun twice(a: S32) -> S32 { ret a }
  cmp k: (S32, S32) = twice((1, 2))..
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_call_fold_in_an_array_size,
  SppCompTimeConstantError, R"(
  cmp fun twice(a: USize) -> USize { ret a }
  fun f() -> Void { let a = [0; twice((1_uz, 2_uz))..] }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_call_fold_in_a_comptime_function,
  SppCompTimeConstantError, R"(
  cmp fun twice(a: S32) -> S32 { ret a }
  cmp fun g(a: S32) -> S32 {
    let t = twice((a, 2))..
    ret 1
  }
  cmp k: S32 = g(1)
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_pack_spread_in_a_comptime_function,
  SppCompTimeConstantError, R"(
  cmp fun g[..Ts](..a: Ts) -> S32 { ret 1 }
  cmp fun h[..Ts](..a: Ts) -> S32 { ret g(..a) }
  cmp k: S32 = h(1, 2)
)");

// An instance made inside a template may bind its parameters to that template's own, which have no value: a call in a
// type over one is left for each instantiation, not folded, which crashed the compiler (open-bugs #73).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_call_on_an_open_generic_in_a_parameter_type, R"(
  cls Box[cmp n: U32] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  fun take[cmp k: U32](b: Box[n=own(k)]) -> Void { }
  fun give[cmp k: U32](b: Box[n=own(k)]) -> Void { take[k](b) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_call_given_an_open_generic_in_a_parameter_type, R"(
  cls Box[cmp n: U32] { }
  cmp fun own[cmp k: U32]() -> U32 { ret k + 1_u32 }
  fun take[cmp k: U32](b: Box[n=own[k]()]) -> Void { }
  fun give[cmp k: U32](b: Box[n=own[k]()]) -> Void { take[k](b) }
)");

// A comp argument is analysed where it is written, whatever is in it: one holding an operator was analysed on a copy,
// so a call around it had no type, which crashed the compiler (open-bugs #74).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_call_on_an_operation_in_a_parameter_type, R"(
  cls Box[cmp n: U32] { }
  cls Any[T, cmp n: T] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  fun f[cmp k: U32](b: Box[n=own(k + 1_u32)]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_call_on_an_operation_as_a_comp_argument, R"(
  cls Box[cmp n: U32] { }
  cls Any[T, cmp n: T] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  fun f[cmp k: U32]() -> Void { let b = Box[n=own(own(k + 1_u32) + 1_u32)]() }
  fun g() -> Void { f[3_u32]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_operation_on_a_call_as_a_comp_argument, R"(
  cls Box[cmp n: U32] { }
  cls Any[T, cmp n: T] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  fun f[cmp k: U32]() -> Void { let b = Box[n=own(k) + 1_u32]() }
  fun g() -> Void { f[3_u32]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_call_for_a_generic_typed_comp_parameter, R"(
  cls Box[cmp n: U32] { }
  cls Any[T, cmp n: T] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  fun f[cmp k: U32]() -> Void { let b = Any[U32, own(k + 1_u32)]() }
  fun g() -> Void { f[3_u32]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_call_typing_an_inferred_generic, R"(
  cls Box[cmp n: U32] { }
  cls Any[T, cmp n: T] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  fun f[cmp k: U32]() -> Void { let b = Any[n=own(k + 1_u32)]() }
  fun g() -> Void { f[3_u32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_call_on_an_operation_of_the_wrong_type,
  SppTypeMismatchError, R"(
  cls Box[cmp n: U32] { }
  cls Any[T, cmp n: T] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cmp fun big(k: U32) -> U64 { ret 1_u64 }
  fun f[cmp k: U32]() -> Void { let b = Box[n=big(k + 1_u32)]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_call_on_a_binding_to_an_operation, R"(
  cls Box[cmp n: U32] { }
  cls Any[T, cmp n: T] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  fun take[cmp k: U32](b: Box[n=own(k)]) -> Void { }
  fun f[cmp k: U32](b: Box[n=own(k + 1_u32)]) -> Void { take[k + 1_u32](b) }
)");

// A call in a type is its value wherever the type goes (open-bugs #75, #76, #104). Most places are covered by
// tests/codegen/check-value-types.sh; these are the ones it does not write.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_closed_call_carried_into_a_yield_type, R"(
  cls Box[T, cmp n: U32] { !public a: T }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cor f() -> std::generator::Gen[Box[T=Bool, n=own(3_u32)]] { gen Box[T=Bool, n=4_u32](a=true) }
  fun g() -> Void { loop x in f() { } }
)");


SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_closed_call_as_an_array_length_in_a_parameter_type, R"(
  cmp fun len(k: USize) -> USize { ret k + 1_uz }
  fun f(b: [Bool; len(1_uz)]) -> Bool { ret true }
  fun g() -> Void { let r = f([true, false]) }
)");





SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_call_given_a_generic_substituted, R"(
  cls Box[cmp n: U32] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cmp fun mk[cmp k: U32]() -> U32 { ret k + 1_u32 }
  fun f[cmp k: U32](b: Box[n=mk[k]()]) -> Void { }
  fun g() -> Void { f[3_u32](Box[n=4_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_call_over_differently_named_generics, R"(
  cls Box[cmp n: U32] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  fun f[cmp k: U32](b: Box[n=own(k)]) -> Void { }
  fun g[cmp j: U32](b: Box[n=own(j)]) -> Void { f[j](b) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_call_over_same_named_generics,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Box[cmp n: U32] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  fun f[cmp k: U32](b: Box[n=own(k)]) -> Void { }
  fun g[cmp j: U32, cmp k: U32](b: Box[n=own(k)]) -> Void { f[j](b) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_call_substituted_to_another_value,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Box[cmp n: U32] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  fun f[cmp k: U32](b: Box[n=own(k)]) -> Void { }
  fun g() -> Void { f[3_u32](Box[n=3_u32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_call_overflowing_once_substituted,
  SppIntegerOutOfBoundsError, R"(
  cls Box[cmp n: U32] { }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cls Tiny[cmp n: U8] { }
  cmp fun inc(k: U8) -> U8 { ret k + 1_u8 }
  fun f[cmp k: U8]() -> Void { let b = Tiny[n=inc(k)]() }
  fun g() -> Void { f[255_u8]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_call_in_a_signature_of_a_function_whose_own_signature_holds_one, R"(
  cls Box[T, cmp n: U32] { !public a: T }
  sup [T, cmp n: U32] Box[T, n] { !public fun value(&self) -> U32 { ret n } }
  fun f(b: Box[U32, third(2_u32)]) -> U32 { ret b.value() }
  cmp fun third(k: U32) -> U32 { ret second(Box[U32, 3_u32](a=k)) }
  cmp fun second(b: Box[U32, own(2_u32)]) -> U32 { ret own(b.a) }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  fun g() -> U32 { ret f(Box[U32, 3_u32](a=7_u32)) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_valid_call_in_a_generic_alias_and_an_alias_of_it, R"(
  cls Box[T, cmp n: U32] { !public a: T }
  sup [T, cmp n: U32] Box[T, n] { !public fun value(&self) -> U32 { ret n } }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  type Al[T] = Box[T, own(3_u32)]
  type Al2 = Al[U32]
  cls H[T] { !public b: Al[T] }
  sup [T] H[T] { !public fun get(&self, o: &Al[T]) -> U32 { ret self.b.value() + o.value() } }
  fun g(h: &H[U32], o: &Al2) -> U32 { ret h.get(o) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_call_in_its_own_signature,
  SppCompTimeConstantError, R"(
  cls Box[T, cmp n: U32] { !public a: T }
  cmp fun own(b: Box[U32, own(Box[U32, 3_u32](a=1_u32))]) -> U32 { ret b.a }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_unknown_class_constant_in_a_signature,
  SppIdentifierUnknownError, R"(
  cls Box[T, cmp n: U32] { !public a: T }
  cls W { }
  fun f(b: Box[U32, W::nope]) -> U32 { ret b.a }
)");

SPP_TEST_CMP_VALUES(
  TestCompTimeElements,
  test_read_an_element_of_a_repeated_array, R"(
  cmp fun local() -> U32 {
    let a = [4_u32; 2_uz]
    ret a.1
  }
  cmp fun param(a: [U32; 2_uz]) -> U32 { ret a.1 }
  cmp r: [U32; 3_uz] = [5_u32; 3_uz]
  cmp a: U32 = local()
  cmp b: U32 = param([6_u32; 2_uz])
  cmp c: U32 = r.2
)", {"a", "4_u32"}, {"b", "6_u32"}, {"c", "5_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeElements,
  test_destructure_a_repeated_array, R"(
  cmp fun f() -> U32 {
    let [a, b] = [4_u32; 2_uz]
    ret a + b
  }
  cmp a: U32 = f()
)", {"a", "8_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeElements,
  test_match_an_element_of_a_repeated_array, R"(
  cmp fun f(a: [S32; 2_uz]) -> S32 {
    ret case a of {
      is [1, 1] { 10 }
      is [_, b] { b }
    }
  }
  cmp a: S32 = f([1; 2_uz])
  cmp b: S32 = f([7; 2_uz])
)", {"a", "10_s32"}, {"b", "7_s32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeElements,
  test_write_one_element, R"(
  cmp fun rep() -> U32 {
    let mut a = [4_u32; 3_uz]
    a.1 = 9_u32
    ret a.0 * 100_u32 + a.1 * 10_u32 + a.2
  }
  cmp fun arr() -> U32 {
    let mut a = [4_u32, 5_u32]
    a.1 = 9_u32
    ret a.0 * 10_u32 + a.1
  }
  cmp fun tup() -> U32 {
    let mut a = (4_u32, 5_u32)
    a.0 = 9_u32
    ret a.0 * 10_u32 + a.1
  }
  cmp a: U32 = rep()
  cmp b: U32 = arr()
  cmp c: U32 = tup()
)", {"a", "494_u32"}, {"b", "49_u32"}, {"c", "95_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeElements,
  test_write_through_nested_parts, R"(
  cls P { !public a: U32 }
  sup P ext Copy { }
  cls Q { !public t: (U32, [P; 2_uz]) }
  cmp fun nested() -> U32 {
    let mut a = [[4_u32; 2_uz]; 2_uz]
    a.1.0 = 7_u32
    ret a.0.0 * 100_u32 + a.1.0 * 10_u32 + a.1.1
  }
  cmp fun object() -> U32 {
    let mut q = Q(t=(1_u32, [P(a=3_u32); 2_uz]))
    q.t.1.0.a = 5_u32
    ret q.t.0 * 100_u32 + q.t.1.0.a * 10_u32 + q.t.1.1.a
  }
  cmp a: U32 = nested()
  cmp b: U32 = object()
)", {"a", "474_u32"}, {"b", "153_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeElements,
  test_element_given_to_a_mutable_parameter, R"(
  cmp fun add(x: &mut U32) -> Void { x += 5_u32 }
  cmp fun f() -> U32 {
    let mut a = [4_u32; 2_uz]
    add(&mut a.1)
    ret a.0 * 10_u32 + a.1
  }
  cmp a: U32 = f()
)", {"a", "49_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeElements,
  test_copy_keeps_its_own_elements, R"(
  cmp fun f() -> U32 {
    let mut a = [4_u32; 2_uz]
    let b = a
    a.0 = 9_u32
    ret a.0 * 10_u32 + b.0
  }
  cmp a: U32 = f()
)", {"a", "94_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeElements,
  test_object_fields_defaulted_and_spread, R"(
  cls P {
    !public a: U32 = 1_u32
    !public b: U32 = 2_u32
  }
  cls Q { !public p: P }
  cmp fun dflt() -> U32 {
    let mut q = Q(p=P(b=5_u32))
    q.p.a = 7_u32
    ret q.p.a * 10_u32 + q.p.b
  }
  cmp fun spread() -> U32 {
    let old = P(a=3_u32, b=4_u32)
    let mut p = P(a=6_u32, ..old)
    p.a = 8_u32
    ret p.a * 10_u32 + p.b
  }
  cmp a: U32 = dflt()
  cmp b: U32 = spread()
)", {"a", "75_u32"}, {"b", "84_u32"});

// A "cmp" call folds its template's body, so whatever generics the body names, the function's own and those of the
// block it is in, are read as the call binds them (open-bugs #117).
SPP_TEST_CMP_VALUES(
  TestCompTimeGenerics,
  test_method_reads_its_blocks_parameter, R"(
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] {
    !public cmp fun fr(&self) -> U32 { ret n }
    !public cmp fun st() -> U32 { ret n + 1_u32 }
    !public cmp fun ad[cmp m: U32](&self) -> U32 { ret n * 10_u32 + m }
  }
  cmp a: U32 = Fr[4_u32]().fr()
  cmp b: U32 = Fr[5_u32]().fr()
  cmp c: U32 = Fr[6_u32]::st()
  cmp d: U32 = Fr[4_u32]().ad[3_u32]()
)", {"a", "4_u32"}, {"b", "5_u32"}, {"c", "7_u32"}, {"d", "43_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeGenerics,
  test_method_calls_another_of_its_block, R"(
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] {
    !public cmp fun two(&self) -> U32 { ret self.fr() + Self::st() + n }
    !public cmp fun fr(&self) -> U32 { ret n }
    !public cmp fun st() -> U32 { ret n * 10_u32 }
  }
  cmp a: U32 = Fr[4_u32]().two()
  cmp b: U32 = Fr[5_u32]().two()
)", {"a", "48_u32"}, {"b", "60_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeGenerics,
  test_method_of_a_generic_super_class, R"(
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] { !public cmp fun fr(&self) -> U32 { ret n } }
  cls Foo { }
  sup Foo ext Fr[4_u32] { }
  cmp a: U32 = Foo().fr()
)", {"a", "4_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeGenerics,
  test_function_passes_its_parameter_on, R"(
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] {
    !public cmp fun fr(&self) -> U32 { ret n }
    !public cmp fun up() -> Fr[n + 1_u32] { ret Fr[n + 1_u32]() }
  }
  cmp fun own[cmp m: U32]() -> U32 { ret Fr[m]().fr() }
  cmp fun next[cmp m: U32]() -> U32 { ret Fr[m + 1_u32]().fr() }
  cmp fun zero[cmp w: U32]() -> std::num::sized_integer::SizedInteger[w, true] {
    ret std::num::sized_integer::SizedInteger[w, true]::zero()
  }
  cmp a: U32 = own[6_u32]()
  cmp b: U32 = next[6_u32]()
  cmp c: U32 = Fr[4_u32]::up().fr()
  cmp d: S64 = zero[64_u32]()
)", {"a", "6_u32"}, {"b", "7_u32"}, {"c", "5_u32"}, {"d", "0_s64"});

SPP_TEST_CMP_VALUES(
  TestCompTimeGenerics,
  test_constant_of_a_generic_block, R"(
  cls C[cmp n: U32] { }
  sup [cmp n: U32] C[n] {
    !public cmp dbl: U32 = n * 2_u32
    !public cmp fun f(&self) -> U32 { ret Self::dbl }
  }
  cmp a: U32 = C[4_u32]().f()
  cmp b: U32 = C[5_u32]().f()
)", {"a", "8_u32"}, {"b", "10_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeGenerics,
  test_value_made_in_a_generic_body_is_matched, R"(
  cmp fun has[T](a: T) -> U32 {
    let o: Opt[T] = Some(val=a)
    ret case o of {
      is Some[T](val) { 1_u32 }
      else { 0_u32 }
    }
  }
  cmp fun given[T](o: Opt[T]) -> U32 {
    ret case o of {
      is Some[T](val) { 1_u32 }
      is None() { 0_u32 }
    }
  }
  cmp a: U32 = has(true)
  cmp b: U32 = given[Bool](Some(val=true))
  cmp c: U32 = given[Bool](None)
)", {"a", "1_u32"}, {"b", "1_u32"}, {"c", "0_u32"});

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeGenerics,
  test_valid_value_made_in_a_generic_body_has_the_calls_type, R"(
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] {
    !public cmp fun mk() -> Fr[n] { ret Fr[n]() }
    !public fun fr(&self) -> U32 { ret n }
  }
  cls Box[T] { !public a: T }
  cmp fun box[T](a: T) -> Box[T] { ret Box[T](a=a) }
  cmp fun pair[T](a: T) -> (T, Bool) { ret (a, true) }
  cls A[cmp n: USize] { }
  sup [cmp n: USize] A[n] { !public cmp fun ar() -> [U32; n] { ret [3_u32; n] } }
  cmp f: Fr[4_u32] = Fr[4_u32]::mk()
  cmp b: Box[U32] = box(5_u32)
  cmp p: (U32, Bool) = pair(5_u32)
  cmp r: [U32; 2_uz] = A[2_uz]::ar()
  fun g() -> U32 { ret f.fr() + b.a + p.0 + r.1 }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeGenerics,
  test_valid_method_named_in_a_type, R"(
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] { !public cmp fun fr(&self) -> U32 { ret n } }
  cls Box[T, cmp n: U32] { !public a: T }
  fun f() -> U32 {
    let a: Box[U32, 4_u32] = Box[U32, Fr[4_u32]().fr()](a=1_u32)
    let b: Box[U32, 5_u32] = Box[U32, Fr[5_u32]().fr()](a=2_u32)
    ret a.a + b.a + Fr[4_u32]().fr()
  }
)");

SPP_TEST_CMP_VALUES(
  TestGenericLengthIndex,
  test_element_at_compile_time, R"(
  cmp fun f[cmp n: USize]() -> U32 {
    let mut a = [3_u32; n]
    a.1 = 5_u32
    ret a.0 + a.1
  }
  cmp a: U32 = f[2_uz]()
)", {"a", "8_u32"});

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericLengthIndex,
  test_invalid_element_at_compile_time,
  SppMemberAccessOutOfBoundsError, R"(
  cmp fun f[cmp n: USize]() -> U32 {
    let a = [3_u32; n]
    ret a.1
  }
  cmp a: U32 = f[1_uz]()
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericLengthIndex,
  test_valid_in_bounds_of_every_length_used, R"(
  fun f[cmp n: USize]() -> U32 {
    let mut a = [3_u32; n]
    a.0 = 4_u32
    ret a.1
  }
  fun g() -> U32 { ret f[2_uz]() + f[3_uz]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericLengthIndex,
  test_invalid_out_of_bounds_of_one_length_used,
  SppMemberAccessOutOfBoundsError, R"(
  fun f[cmp n: USize]() -> U32 {
    let a = [3_u32; n]
    ret a.1
  }
  fun g() -> U32 { ret f[2_uz]() + f[1_uz]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericLengthIndex,
  test_valid_function_never_called, R"(
  fun f[cmp n: USize]() -> U32 {
    let a = [3_u32; n]
    ret a.9
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericLengthIndex,
  test_valid_parameters_and_attributes, R"(
  cls P { !public a: U32 }
  cls A[cmp n: USize] { !public v: [U32; n] }
  sup [cmp n: USize] A[n] { !public fun second(&self) -> U32 { ret self.v.1 } }
  fun value[cmp n: USize](a: [P; n]) -> U32 { ret a.1.a }
  fun borrow[cmp n: USize](a: &[U32; n]) -> U32 { ret a.1 }
  fun change[cmp n: USize](a: &mut [U32; n]) -> Void { a.1 = 9_u32 }
  fun nested[cmp n: USize](a: &[[U32; n]; 2_uz]) -> U32 { ret a.1.0 }
  fun g() -> U32 {
    let mut a = [1_u32, 2_u32]
    change(&mut a)
    ret A(v=a).second() + borrow(&a) + nested(&[a, a]) + value([P(a=1_u32), P(a=2_u32)])
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericLengthIndex,
  test_invalid_element_moved_twice,
  SppUninitializedMemoryUseError, R"(
  fun f[cmp n: USize](a: [Str; n]) -> Void {
    let x = a.0
    let y = a.0
  }
  fun g() -> Void { f([Str::from("a"), Str::from("b")]) }
)");

// "..base" gives an object the attributes its other arguments leave out, at compile time as at run time.
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_object_default_from_a_constant, R"(
  cls P {
    !public a: U32
    !public b: U32
    !public c: U32
  }
  cmp base: P = P(a=1_u32, b=2_u32, c=3_u32)
  cmp over: P = P(b=20_u32, ..base)
  cmp x: U32 = over.a
  cmp y: U32 = over.b
  cmp z: U32 = over.c
  cmp kept: U32 = base.b
)", {"x", "1_u32"}, {"y", "20_u32"}, {"z", "3_u32"}, {"kept", "2_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_object_default_from_a_parameter, R"(
  cls P {
    !public a: U32
    !public b: U32
  }
  cmp fun with_b(p: P, b: U32) -> P { ret P(b=b, ..p) }
  cmp one: P = with_b(P(a=1_u32, b=2_u32), 20_u32)
  cmp two: P = with_b(P(a=5_u32, b=6_u32), 30_u32)
  cmp w: U32 = one.a
  cmp x: U32 = one.b
  cmp y: U32 = two.a
  cmp z: U32 = two.b
)", {"w", "1_u32"}, {"x", "20_u32"}, {"y", "5_u32"}, {"z", "30_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_object_default_in_a_generic_argument, R"(
  cls P {
    !public a: U32
    !public b: U32
  }
  sup P ext Copy { }
  cmp base: P = P(a=1_u32, b=2_u32)
  cmp fun first[cmp p: P]() -> U32 { ret p.a }
  cmp fun second[cmp p: P]() -> U32 { ret p.b }
  cmp x: U32 = first[P(b=20_u32, ..base)]()
  cmp y: U32 = second[P(b=20_u32, ..base)]()
)", {"x", "1_u32"}, {"y", "20_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_object_default_with_an_inherited_attribute, R"(
  cls Q {
    !public a: U32
  }
  cls P {
    !public b: U32
  }
  sup P ext Q { }
  cmp base: P = P(a=1_u32, b=2_u32)
  cmp over: P = P(b=20_u32, ..base)
  cmp x: U32 = over.a
  cmp y: U32 = over.b
)", {"x", "1_u32"}, {"y", "20_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_object_default_of_a_generic_class, R"(
  cls P[T] {
    !public a: T
    !public b: U32
  }
  cmp base: P[U32] = P[U32](a=1_u32, b=2_u32)
  cmp over: P[U32] = P[U32](b=20_u32, ..base)
  cmp x: U32 = over.a
  cmp y: U32 = over.b
)", {"x", "1_u32"}, {"y", "20_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_object_default_giving_the_generics, R"(
  cls P[T] {
    !public a: T
    !public b: U32
  }
  cmp base: P[U32] = P(a=1_u32, b=2_u32)
  cmp over: P[U32] = P(b=20_u32, ..base)
  cmp x: U32 = over.a
  cmp y: U32 = over.b
)", {"x", "1_u32"}, {"y", "20_u32"});

// An object read again where a generic is known keeps what "..base" gave it, rather than being filled with zeros.
SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_object_default_in_a_generic_parameters_default, R"(
  cls P {
    !public a: U32
    !public b: U32
  }
  sup P ext Copy { }
  cmp base: P = P(a=7_u32, b=2_u32)
  cmp fun first[cmp n: U32, cmp p: P = P(b=n, ..base)]() -> U32 { ret p.a }
  cmp fun second[cmp n: U32, cmp p: P = P(b=n, ..base)]() -> U32 { ret p.b }
  cmp x: U32 = first[5_u32]()
  cmp y: U32 = second[5_u32]()
  cmp z: U32 = second[6_u32]()
)", {"x", "7_u32"}, {"y", "5_u32"}, {"z", "6_u32"});

SPP_TEST_CMP_VALUES(
  TestCompTimeValues,
  test_object_default_in_a_signature_type, R"(
  cls P {
    !public a: U32
    !public b: U32
  }
  cls T[cmp p: P] { !public v: U32 }
  cmp base: P = P(a=7_u32, b=2_u32)
  cmp fun first[cmp p: P](t: T[p]) -> U32 { ret p.a + t.v }
  cmp fun make[cmp n: U32]() -> T[P(b=n, ..base)] { ret T[P(b=n, ..base)](v=n) }
  cmp x: U32 = first(make[5_u32]())
)", {"x", "12_u32"});

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCompTimeValues,
  test_object_with_two_attributes_of_one_name_in_a_generic_argument, R"(
  cls A { !public v: U32 }
  cls B { !public v: Bool }
  cls P { !public b: U32 }
  sup P ext A { }
  sup P ext B { }
  cls T[cmp n: U32, cmp p: P = P(b=n)] { }
  fun make[cmp n: U32]() -> T[n] { ret T[n]() }
  fun f() -> Void {
    let t = make[5_u32]()
    let u: T[5_u32, P(b=5_u32)] = make[5_u32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestCompTimeValues,
  test_invalid_object_default_of_another_class,
  SppTypeMismatchError, R"(
  cls P {
    !public a: U32
    !public b: U32
  }
  cls Q {
    !public a: U32
    !public b: U32
  }
  cmp base: Q = Q(a=1_u32, b=2_u32)
  cmp over: P = P(b=20_u32, ..base)
)");

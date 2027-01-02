#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_function_parameter_group_duplicate_parameter_name,
  SppIdentifierDuplicateError, R"(
  fun f(a: S32, b: S32, a: S32) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_function_parameter_group_order_invalid_req_self,
  SppOrderInvalidError, R"(
  cls A { }
  sup A {
    fun f(a: S32, self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_function_parameter_group_order_invalid_opt_self,
  SppOrderInvalidError, R"(
  cls A { }
  sup A {
    fun f(a: S32 = 0, self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_function_parameter_group_order_invalid_var_self,
  SppOrderInvalidError, R"(
  cls A { }
  sup A {
    fun f(..a: S32, self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_function_parameter_group_order_invalid_opt_req,
  SppOrderInvalidError, R"(
  fun f(a: S32 = 0, b: S32) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_function_parameter_group_order_invalid_var_req,
  SppOrderInvalidError, R"(
  fun f(..a: S32, b: S32) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_function_parameter_group_order_invalid_var_opt,
  SppOrderInvalidError, R"(
  fun f(..a: S32, b: S32 = 0) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_function_parameter_group_multiple_self,
  SppMultipleSelfParametersError, R"(
  cls A { }
  sup A {
    fun f(self, &mut self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_function_parameter_group_multiple_variadic,
  SppMultipleVariadicParametersError, R"(
  fun f(..a: S32, ..b: S32) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_empty,
  R"(
  fun f() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_self,
  R"(
  cls A { }
  sup A {
    fun f(self) -> Void {
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_req,
  R"(
  fun f(a: S32) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_opt,
  R"(
  fun f(a: S32 = 0) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_var,
  R"(
  fun f(..a: S32) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_req_opt,
  R"(
  fun f(a: S32, b: S32 = 0) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_req_var,
  R"(
  fun f(a: S32, ..b: S32) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_opt_var,
  R"(
  fun f(a: S32 = 0, ..b: S32) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_self_req,
  R"(
  cls A { }
  sup A {
    fun f(self, a: S32) -> Void {
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_self_opt,
  R"(
  cls A { }
  sup A {
    fun f(self, a: S32 = 0) -> Void {
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_self_var,
  R"(
  cls A { }
  sup A {
    fun f(self, ..a: S32) -> Void {
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_all_kinds_ordered,
  R"(
  cls A { }
  sup A {
    fun f(self, a: S32, b: S32 = 0, ..c: S32) -> Void {
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_function_parameter_group_req_opt_var,
  R"(
  fun f(a: S32, b: S32 = 0, ..c: S32) -> Void { }
)");

// A variadic parameter holds a pack: in the template it is read element by element, typed as its element; each
// instantiation (one per argument count) reads its tuple, where the index is checked.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_variadic_parameter_element_access, R"(
  fun g(..xs: S32) -> S32 { ret xs.0 + xs.1 }
  fun f() -> Void { let a = g(1, 2) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_variadic_generic_parameter_element_access, R"(
  fun g[..Ts](..a: Ts) -> Void {
    let x = a.0
  }
  fun f() -> Void { g(1, true) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_variadic_comp_parameter_element_access, R"(
  fun g[cmp ..n: Bool]() -> Bool { ret n.0 }
  fun f() -> Void { let b = g[true, false]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_variadic_parameter_called_with_no_arguments, R"(
  fun g(..xs: S32) -> Void { }
  fun f() -> Void { g() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_variadic_parameter_element_out_of_range,
  SppMemberAccessOutOfBoundsError, R"(
  fun g(..xs: S32) -> S32 { ret xs.2 }
  fun f() -> Void { let a = g(1, 2) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_variadic_comp_parameter_element_out_of_range,
  SppMemberAccessOutOfBoundsError, R"(
  fun g[cmp ..n: Bool]() -> Bool { ret n.2 }
  fun f() -> Void { let b = g[true, false]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_tuple_destructuring_parameters_with_skips, R"(
  fun first((a, _, ..): (S32, S32, S32, S32)) -> S32 {
    ret a
  }

  fun sum_rest((a, ..others): (S32, S32, S32)) -> S32 {
    let (b, c) = others
    ret a + b + c
  }

  fun f() -> S32 {
    ret first((1, 2, 3, 4)) + sum_rest((1, 2, 3))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_destructured_parameter_in_generic_function, R"(
  fun swap[T]((a, b): (T, T)) -> (T, T) { ret (b, a) }
  fun f() -> Void {
    let x = swap((1, 2))
  }
)");

// A pattern is taken apart by a "let" in the body ("param_patterns"); what it reads is run by "check-drops.sh".
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_pattern_binding_a_parameters_name,
  SppIdentifierDuplicateError, R"(
  fun f(a: S32, (a, b): (S32, S32)) -> S32 { ret b }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_two_patterns_binding_one_name,
  SppIdentifierDuplicateError, R"(
  fun f((a, b): (S32, S32), (c, a): (S32, S32)) -> S32 { ret b }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_closure_pattern_binding_a_parameters_name,
  SppIdentifierDuplicateError, R"(
  fun f() -> Void {
    let c = |a: S32, (a, b): (S32, S32)| b
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_pattern_size_mismatch,
  SppVariableTupleDestructureTupleSizeMismatchError, R"(
  fun f((a, b, c): (S32, S32)) -> S32 { ret a }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_abstract_pattern_size_mismatch,
  SppVariableTupleDestructureTupleSizeMismatchError, R"(
  cls A { }
  sup A {
    !abstract_method
    fun f(&self, (a, b, c): (S32, S32)) -> S32 { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_abstract_method_with_a_pattern_and_a_body,
  SppEmptyBodyRequiredError, R"(
  cls A { }
  sup A {
    !abstract_method
    fun f(&self, (a, b): (S32, S32)) -> S32 { ret a }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_use_of_a_pattern_name_moved,
  SppUninitializedMemoryUseError, R"(
  fun f((a, b): (Str, Str)) -> Str {
    let c = a
    ret a
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_patterns_wherever_a_parameter_is, R"(
  cls P { !public x: S32 }

  cls A { }
  sup A {
    !abstract_method
    fun f(&self, (a, b): (S32, S32)) -> S32 { }
  }
  cls B { }
  sup B ext A {
    fun f(&self, (mut a, b): (S32, S32)) -> S32 { ret a + b }
  }

  fun two((a, _): (S32, Str), P(x): P) -> S32 { ret a + x }
  fun none((_, _): (S32, Str)) -> Void { }

  fun f() -> Void {
    let c = |(a, b): (S32, S32)| a + b
    let d = |(a, b): (S32, S32)| { ret a + b }
    let e = c((1, 2)) + d((3, 4)) + two((1, Str::new()), P(x=2))
    none((1, Str::new()))
  }
)");

// Both are values in one scope: calling it crashed the compiler.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_parameter_named_as_a_comp_generic,
  SppIdentifierDuplicateError, R"(
  fun f[cmp n: U32](n: U32) -> U32 { ret n }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_optional_parameter_named_as_a_comp_generic,
  SppIdentifierDuplicateError, R"(
  fun f[cmp n: U32](n: U32 = 3_u32) -> U32 { ret n }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_variadic_parameter_named_as_a_comp_generic,
  SppIdentifierDuplicateError, R"(
  fun f[cmp n: U32](..n: U32) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_pattern_parameter_named_as_a_comp_generic,
  SppIdentifierDuplicateError, R"(
  fun f[cmp n: U32]((n, b): (U32, U32)) -> U32 { ret n }
)");

// The block's generics are in scope too: this built, and crashed as it ran.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_method_parameter_named_as_a_blocks_comp_generic,
  SppIdentifierDuplicateError, R"(
  cls A[cmp n: U32] { }

  sup [cmp n: U32] A[n] {
    !public fun g(&self, n: U32) -> U32 { ret n }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_local_named_as_a_comp_generic, R"(
  fun f[cmp n: U32]() -> U32 {
    let n = 9_u32
    ret n
  }

  fun g() -> Void {
    let a = f[4_u32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_one_attribute_under_two_aliases, R"(
  cls Q { !public x: S32 }
  fun f((Q(x as a), Q(x as b)): (Q, Q)) -> S32 { ret a * 10_s32 + b }
  fun g() -> Void {
    let r = f((Q(x=1_s32), Q(x=2_s32)))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_two_parameters_aliasing_one_attribute, R"(
  cls Q { !public x: S32 }
  fun f(Q(x as a): Q, Q(x as b): Q) -> S32 { ret a * 10_s32 + b }
  fun g() -> Void {
    let r = f(Q(x=1_s32), Q(x=2_s32))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_parameter_named_as_an_aliased_attribute, R"(
  cls Q { !public x: S32 }
  fun f(Q(x as a): Q, x: S32) -> S32 { ret a * 10_s32 + x }
  fun g() -> Void {
    let r = f(Q(x=1_s32), 2_s32)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterGroupAst,
  test_valid_closure_pattern_with_two_aliases, R"(
  cls Q { !public x: S32 }
  fun g() -> Void {
    let c = |(Q(x as a), Q(x as b)): (Q, Q)| a * 10_s32 + b
    let r = c((Q(x=1_s32), Q(x=2_s32)))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_alias_named_as_a_parameter,
  SppIdentifierDuplicateError, R"(
  cls Q { !public x: S32 }
  fun f(Q(x as a): Q, a: S32) -> S32 { ret a }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_nested_attribute_binding_named_as_a_parameter,
  SppIdentifierDuplicateError, R"(
  cls P2 { !public p: (S32, S32) }
  fun f(P2(p=(a, b)): P2, b: S32) -> S32 { ret a }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_alias_named_as_a_comp_generic,
  SppIdentifierDuplicateError, R"(
  cls Q { !public x: S32 }
  fun f[cmp a: S32](Q(x as a): Q) -> S32 { ret a }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_alias_twice_in_one_pattern,
  SppIdentifierDuplicateError, R"(
  cls Q { !public x: S32 }
  fun f((Q(x as a), Q(x as a)): (Q, Q)) -> S32 { ret a }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterGroupAst,
  test_invalid_closure_alias_named_as_a_parameter,
  SppIdentifierDuplicateError, R"(
  cls Q { !public x: S32 }
  fun g() -> Void {
    let c = |Q(x as a): Q, a: S32| a
  }
)");

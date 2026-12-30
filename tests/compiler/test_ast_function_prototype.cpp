#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_conflict_free_functions,
  SppFunctionPrototypeConflictError, R"(
  fun f(a: Bool) -> Void { }
  fun f(a: Bool) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_conflict_different_sup_blocks,
  SppFunctionPrototypeConflictError, R"(
  cls MyType { }

  sup MyType {
    fun f(a: Bool) -> Void { }
  }

  sup MyType {
    fun f(a: Bool) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_conflict_same_sup_block,
  SppFunctionPrototypeConflictError, R"(
  cls MyType { }

  sup MyType {
    fun f(a: Bool) -> Void { }
    fun f(a: Bool) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_conflict_with_optional_param_vs_no_param,
  SppFunctionPrototypeConflictError, R"(
  fun f() -> Void { }
  fun f(a: Bool = false) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_conflict_with_optional_param_vs_one_param,
  SppFunctionPrototypeConflictError, R"(
  fun f(a: Bool) -> Void { }
  fun f(a: Bool, b: Bool = true) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_conflict_with_variadic_param_vs_no_param,
  SppFunctionPrototypeConflictError, R"(
  fun f() -> Void { }
  fun f(..a: Bool) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_conflict_with_variadic_param_vs_one_param,
  SppFunctionPrototypeConflictError, R"(
  fun f(a: Bool) -> Void { }
  fun f(a: Bool, ..b: Bool) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_conflict_with_one_param_vs_optional_param,
  SppFunctionPrototypeConflictError, R"(
  fun f(a: Bool = false) -> Void { }
  fun f(a: Bool) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_conflict_with_two_params_vs_optional_param_and_one_param,
  SppFunctionPrototypeConflictError, R"(
  fun f(a: Str, b: Bool = false) -> Void { }
  fun f(a: Str, b: Bool) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_conflict_ignoring_self_variation,
  SppFunctionPrototypeConflictError, R"(
  cls A { }
  sup A {
    fun f(&self, a: Bool) -> Void { }
    fun f(&mut self, a: Bool) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_conflict_with_same_self_and_optional_param_vs_no_param_same_sup_block,
  SppFunctionPrototypeConflictError, R"(
  cls A { }
  sup A {
    fun f(&self, a: Bool = false) -> Void { }
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_conflict_with_same_self_and_optional_param_vs_no_param_different_sup_blocks,
  SppFunctionPrototypeConflictError, R"(
  cls A { }
  sup A {
    fun f(&self, a: Bool = false) -> Void { }
  }
  sup A {
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_self_in_free_function,
  SppSelfIdentifierInvalidContextError, R"(
  fun f(&self) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_return_type_mut,
  SppSecondClassBorrowViolationError, R"(
  fun f() -> &mut Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_return_type_ref,
  SppSecondClassBorrowViolationError, R"(
  fun f() -> &Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_return_type_mut_via_generic_substitution,
  SppSecondClassBorrowViolationError, R"(
  fun f[T]() -> T { ret T() }

  fun g() -> Void {
    let x = f[&mut Str]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_return_type_ref_via_generic_substitution,
  SppSecondClassBorrowViolationError, R"(
  fun f[T]() -> T { ret T() }

  fun g() -> Void {
    let x = f[&Str]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionPrototypeAst,
  test_valid_one_parameter, R"(
  fun f[T](a: T) -> Void {
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionPrototypeAst,
  test_valid_no_parameters, R"(
  fun f[T]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionPrototypeAst,
  test_valid_return_type_self_from_self_method, R"(
  cls A { }
  sup A {
    fun f(self) -> Self { ret self }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionPrototypeAst,
  test_valid_return_type_self_from_static_method, R"(
  cls A { }
  sup A {
    fun new() -> Self { ret A() }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionPrototypeAst,
  test_valid_static_method_no_self, R"(
  cls A { }
  sup A {
    fun f() -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionPrototypeAst,
  test_valid_method_with_destructuring_parameter, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  cls Calc { }

  sup Calc {
    !public fun sum(&self, Point(x, y): Point) -> S32 {
      ret x + y
    }
  }

  fun f() -> S32 {
    let c = Calc()
    let s = c.sum(Point(x=1, y=2))
    let Calc() = c
    ret s
  }
)");

// A tuple type holding a borrow stores it, whichever way it is spelled: "(&mut S32,)" is "Tup[&mut S32]" (E2). Only a
// function type's arguments ("FunRef[(&mut S32,), Void]") may name one. The "(..)" spelling was built unmarked as
// written, so the check skipped it (to 2026-12-01).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_parameter_tuple_type_holding_a_borrow,
  SppSecondClassBorrowViolationError, R"(
  fun f(args: (&mut S32,)) -> Void { }
)");

// An array type holding a borrow stores it, as a tuple's does: "[&mut S32; 2_uz]" is "Arr[&mut S32, 2_uz]" (E2). The
// shorthand escaped the check until 2026-12-01.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_parameter_array_type_holding_a_borrow,
  SppSecondClassBorrowViolationError, R"(
  fun f(x: [&mut S32; 2_uz]) -> Void { }
)");

// A variant of a borrow, spelled "A or B", is a parameter type that may hold one: it is never stored.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionPrototypeAst,
  test_valid_parameter_variant_type_holding_a_borrow, R"(
  fun f(x: &Str or Bool) -> Void { }
)");

// A signature naming a value a call gives is worked out once functions can be
// called, by the first thing to need it.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionPrototypeAst,
  test_valid_signature_that_calls_another_overload_of_itself, R"(
  cls Box[T, cmp n: U32] { !public a: T }
  fun g() -> U32 { ret f(Box[U32, 4_u32](a=1_u32)) }
  cmp fun f(b: Box[U32, f()]) -> U32 { ret 9_u32 }
  cmp fun f() -> U32 { ret 4_u32 }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_signature_that_needs_itself,
  SppCompTimeConstantError, R"(
  cls Box[T, cmp n: U32] { !public a: T }
  cmp fun f(b: Box[U32, g()]) -> U32 { ret 1_u32 }
  cmp fun g() -> U32 { ret f(Box[U32, 4_u32](a=1_u32)) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionPrototypeAst,
  test_invalid_duplicate_by_a_called_value_used_before_it,
  SppFunctionPrototypeConflictError, R"(
  cls Box[T, cmp n: U32] { !public a: T }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  fun g() -> Void {
    let x = f(Box[U32, 4_u32](a=1_u32))
  }
  fun f(b: Box[U32, own(3_u32)]) -> U32 { ret 9_u32 }
  fun f(b: Box[U32, own(k=3_u32)]) -> U32 { ret 9_u32 }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionPrototypeAst,
  test_valid_signature_naming_a_called_value_in_a_generic_block, R"(
  cls Box[T, cmp n: U32] { !public a: T }
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cls Q[T] { !public t: T }
  fun g() -> Void {
    let q = Q::mk(2_u32, Box[U32, 4_u32](a=1_u32))
    let x = q.m(Box[U32, 4_u32](a=1_u32))
  }
  sup [T] Q[T] {
    !public fun m(&self, b: Box[T, own(3_u32)]) -> U32 { ret 1_u32 }
    !public fun mk(t: T, b: Box[U32, own(3_u32)]) -> Q[T] { ret Q[T](t=t) }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionTypesOnQuery,
  test_valid_method_type_naming_a_value, R"(
  cls Bx[T, cmp n: U32] { !public a: T }
  cmp fun big() -> U32 { ret 4_u32 }
  sup [T, cmp n: U32] Bx[T, n] {
    !public fun z(&self, o: &Bx[T, big()]) -> U32 { ret 4_u32 }
  }
  fun g(b: &Bx[U32, 1_u32], o: &Bx[U32, 4_u32]) -> U32 { ret b.z(o) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionTypesOnQuery,
  test_valid_method_type_naming_a_value_that_calls_a_method_of_the_block, R"(
  cls Bx[T, cmp n: U32] { !public a: T }
  cmp fun big() -> U32 {
    let b = Bx[U32, 1_u32](a=4_u32)
    ret b.k()
  }
  sup [T, cmp n: U32] Bx[T, n] {
    !public cmp fun k(&self) -> U32 { ret 4_u32 }
    !public fun z(&self, o: &Bx[T, big()]) -> U32 { ret 4_u32 }
  }
  fun g(b: &Bx[U32, 1_u32], o: &Bx[U32, 4_u32]) -> U32 { ret b.z(o) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionTypesOnQuery,
  test_valid_return_type_naming_a_value_that_calls_a_method_of_the_block, R"(
  cls Bx[T, cmp n: U32] { !public a: T }
  cmp fun big() -> U32 {
    let b = Bx[U32, 1_u32](a=4_u32)
    ret b.k()
  }
  sup [T, cmp n: U32] Bx[T, n] {
    !public fun z(&self) -> Opt[Bx[U32, big()]] { ret None }
    !public cmp fun k(&self) -> U32 { ret 4_u32 }
  }
  fun g(b: &Bx[U32, 1_u32]) -> Opt[Bx[U32, 4_u32]] { ret b.z() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionTypesOnQuery,
  test_invalid_unused_method_parameter_type,
  SppIdentifierUnknownError, R"(
  cls P { }
  sup P { fun f(&self, a: Nope) -> Void { } }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionTypesOnQuery,
  test_invalid_unused_function_return_type,
  SppSecondClassBorrowViolationError, R"(
  fun f() -> &U32 { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionTypesOnQuery,
  test_valid_signature_with_a_default_and_a_type_calling_another_overload, R"(
  cls Box[T, cmp n: U32] { !public a: T }
  cmp fun f() -> U32 { ret 4_u32 }
  cmp fun f(b: Box[U32, f()], c: U32 = 4_u32) -> U32 { ret c }
  fun g() -> U32 { ret f(Box[U32, 4_u32](a=1_u32)) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionTypesOnQuery,
  test_valid_method_signature_that_calls_another_overload_of_itself, R"(
  cls Box[T, cmp n: U32] { !public a: T }
  cls Q { }
  sup Q {
    !public cmp fun f(b: Box[U32, Q::f()]) -> U32 { ret 9_u32 }
    !public cmp fun f() -> U32 { ret 4_u32 }
  }
  fun g() -> U32 { ret Q::f(Box[U32, 4_u32](a=1_u32)) }
)");

#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericArgumentTypeAst,
  test_invalid_generic_argument_group_duplicate_named_argument,
  SppIdentifierDuplicateError, R"(
  fun f[T, U]() -> Void { }

  fun g() -> Void {
    f[T=Bool, T=Bool]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericArgumentTypeAst,
  test_invalid_generic_argument_group_invalid_argument_order,
  SppOrderInvalidError, R"(
  fun f[T, U]() -> Void { }

  fun g() -> Void {
    f[T=Bool, Bool]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericArgumentTypeAst,
  test_valid_generic_argument_group_different_names_from_sup_1,
  R"(
  cls A[T] { !public a: T }

  sup [T] A[T] {
    !public fun f(&self) -> Void { }
  }

  fun g() -> Void {
    let a = A(a=5)
    a.f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericArgumentTypeAst,
  test_valid_generic_argument_group_different_names_from_sup_2,
  R"(
  cls A[T] { !public a: T }
  sup [T] A[T] {
    !public fun new(&self) -> A[T] { ret A[T]() }
  }

  sup [T] A[T] {
    !public fun f(&self) -> T {
      let A[T](a) = self.new()
      ret a
    }
  }

  fun g() -> Void {
    let a = A(a=5)
    let mut b = a.f()
    b = a.a
  }
)");

// The two instances are one type to the analysis (variant members are unordered), but two structs to codegen.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericArgumentTypeAst,
  test_valid_variant_generic_arguments_in_another_order, R"(
  cls VarArgHolder[T] { }

  fun f(x: VarArgHolder[S32 or Bool]) -> VarArgHolder[Bool or S32] { ret x }
)");

// "Void" is a zero-sized type, so it is an array's element however the array type is made: written, through an alias,
// or substituted for a generic parameter. As a tuple's element it is a field with no storage.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericArgumentTypeAst,
  test_valid_void_array_element_type, R"(
  fun f(a: Arr[Void, 2_uz]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericArgumentTypeAst,
  test_valid_void_array_element_type_in_an_alias, R"(
  type V = Arr[Void, 2_uz]
  fun f(a: V) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericArgumentTypeAst,
  test_valid_void_array_element_type_through_a_generic_alias, R"(
  type A[T] = Arr[T, 2_uz]
  fun g(a: A[Void]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericArgumentTypeAst,
  test_valid_void_array_element_type_through_a_class_attribute, R"(
  cls B[T] { a: Arr[T, 2_uz] }
  fun g(b: B[Void]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericArgumentTypeAst,
  test_valid_void_array_element_type_through_a_function_instance, R"(
  fun f[T]() -> Void { let a: Arr[T, 2_uz] }
  fun g() -> Void { f[Void]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericArgumentTypeAst,
  test_valid_void_tuple_element_type, R"(
  fun f(t: (Void, S32)) -> Void { }
)");

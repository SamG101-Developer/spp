#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_abstract_type_as_superimposition_target, R"(
  cls A { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_abstract_type_as_superclass, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  sup B ext A {
    fun f(&self) -> Void { }
  }

  fun test_fn() -> B {
    let b = B()
    b.f()
    ret b
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_abstract_type_as_generic_constraint, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  sup B ext A {
    fun f(&self) -> Void { }
  }

  fun g[T: A](t: &T) -> Void {
    t.f()
  }

  fun test_fn() -> Void {
    let b = B()
    g(&b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_fully_implemented_derived_type_is_concrete, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }

    !public
    !abstract_method
    fun g(&self) -> Void { }
  }

  sup B ext A {
    fun f(&self) -> Void { }
    fun g(&self) -> Void { }
  }

  fun h(b: B) -> Void {
  }

  fun test_fn() -> Void {
    let b = B()
    h(b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_implementation_in_separate_sup_block, R"(
  cls A { }
  cls B { }

  sup B ext A {
    fun f(&self) -> Void { }
  }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let b = B()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_overload_does_not_implement_abstract_method,
  SppAbstractTypeUseError, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }

    !public
    !virtual_method
    fun f(&self, a: S32) -> Void { }
  }

  sup B ext A {
    fun f(&self, a: S32) -> Void { }
  }

  fun test_fn() -> Void {
    let b = B()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_derived_type_implementing_nothing_is_abstract,
  SppAbstractTypeUseError, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  sup B ext A { }

  fun test_fn() -> Void {
    let b = B()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_partially_implemented_derived_type_is_abstract,
  SppAbstractTypeUseError, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }

    !public
    !abstract_method
    fun g(&self) -> Void { }
  }

  sup B ext A {
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let b = B()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_abstractness_resolved_down_a_chain, R"(
  cls A { }
  cls B { }
  cls C { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }

    !public
    !abstract_method
    fun g(&self) -> Void { }
  }

  sup B ext A {
    fun f(&self) -> Void { }
  }

  sup C ext B {
    fun g(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let c = C()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_abstract_type_object_initializer,
  SppAbstractTypeUseError, R"(
  cls A { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let a = A()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_abstract_type_as_parameter_type,
  SppAbstractTypeUseError, R"(
  cls A { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun g(a: A) -> Void { }

  fun test_fn() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_abstract_type_as_return_type,
  SppAbstractTypeUseError, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  sup B {
    !public
    !abstract_method
    fun g(&self) -> A { }
  }

  fun test_fn() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_abstract_type_as_class_attribute_type,
  SppAbstractTypeUseError, R"(
  cls A { }
  cls B { a: A }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_abstract_type_as_local_variable_type,
  SppAbstractTypeUseError, R"(
  cls A { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let a: A
  }
)");

// Naming an abstract type as a generic argument produces no value of it; only a type holding one by value does.
// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_abstract_type_as_generic_argument_no_usage, R"(
  cls A { }
  cls B[T] { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun g(b: B[A]) -> Void {
  }

  fun test_fn() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_abstract_type_nested_as_generic_argument_no_usage, R"(
  cls A { }
  cls C[T] { t: T }
  cls B[T] { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun g(b: B[C[A]]) -> Void {
  }

  fun test_fn() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_type_holding_an_abstract_type_as_a_parameter,
  SppAbstractTypeUseError, R"(
  cls A { }
  cls C[T] { t: T }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun g(c: C[A]) -> Void {
    std::mem::ops::drop(c)
  }

  fun test_fn() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_abstract_type_as_a_parameter_still_rejected,
  SppAbstractTypeUseError, R"(
  cls A { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun g(a: A) -> Void {
    std::mem::ops::drop(a)
  }

  fun test_fn() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_borrow_of_abstract_type_as_parameter_type,
  SppAbstractTypeUseError, R"(
  cls A { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun g(a: &A) -> Void { }

  fun test_fn() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_alias_of_abstract_type_is_abstract,
  SppAbstractTypeUseError, R"(
  cls A { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  type AliasA = A

  fun test_fn() -> Void {
    let a = AliasA()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_alias_of_propagated_abstract_type_is_abstract,
  SppAbstractTypeUseError, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  sup B ext A { }

  type AliasB = B

  fun test_fn() -> Void {
    let b = AliasB()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_alias_of_concrete_type_is_usable, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  sup B ext A {
    fun f(&self) -> Void { }
  }

  type AliasB = B

  fun test_fn() -> Void {
    let b = AliasB()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_generic_alias_of_abstract_type_is_abstract,
  SppAbstractTypeUseError, R"(
  cls A[T] { }

  sup [T] A[T] {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  type AliasA[T] = A[T]

  fun test_fn() -> Void {
    let a = AliasA[S32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_generic_abstract_type_substitution_is_abstract,
  SppAbstractTypeUseError, R"(
  cls A[T] { }

  sup [T] A[T] {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let a = A[S32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_generic_derived_type_implementing_abstract_method_is_concrete, R"(
  cls A[T] { }
  cls B[T] { }

  sup [T] A[T] {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  sup [T] B[T] ext A[T] {
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let b = B[S32]()
    b.f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_unsubstituted_generic_parameter_is_not_abstract, R"(
  cls A { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun g[T](t: T) -> T { ret t }

  fun test_fn() -> Void {
    let x = g(123)
  }
)");

// A function's generic argument holds no value by itself: only what is made or returned of it is checked.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_abstract_type_as_an_unused_function_generic_argument, R"(
  cls A { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun g[T]() -> Void { }

  fun test_fn() -> Void {
    g[A]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_abstract_type_substituted_into_class_generic,
  SppAbstractTypeUseError, R"(
  cls A { }
  cls B[T] { t: T }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let b = B[A]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_abstract_type_as_optional_generic_default, R"(
  cls A { }
  cls B[T = A] { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_abstract_constraint_with_concrete_generic_default, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  sup B ext A {
    fun f(&self) -> Void { }
  }

  cls C[T: A = B] { }

  fun test_fn() -> Void {
    let c = C()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_implementation_widening_return_type,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }
  }

  sup B ext A {
    fun f(&self) -> S32 or Bool { ret 123 }
  }

  fun test_fn() -> Void {
    let b = B()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_subroutine_does_not_implement_abstract_coroutine,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    cor f(&self) -> Gen[S32] { }
  }

  sup B ext A {
    fun f(&self) -> Gen[S32] { }
  }

  fun test_fn() -> Void {
    let b = B()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_virtual_method_does_not_make_type_abstract, R"(
  cls A { }

  sup A {
    !public
    !virtual_method
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let a = A()
    a.f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_plain_type_is_not_abstract, R"(
  cls A { }

  sup A {
    !public
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let a = A()
    a.f()
  }
)");

// An abstract type named as a type's generic argument, in a function body, is fine where the type holds no value of
// it: the argument is checked by the type it is given to (once E45 wherever a body named it, though a parameter type
// could). A function's generic argument is still refused (above).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_abstract_type_as_generic_argument_in_a_body, R"(
  cls A { }
  cls B[T] { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  sup [T] B[T] {
    !public
    fun new() -> Self { ret Self() }
  }

  fun test_fn() -> Void {
    let b = B[A]()
    let c: Opt[B[A]] = None
    let d = B[A]::new()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_abstract_type_behind_an_owning_dyn_pointer, R"(
  cls A { }
  cls C { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  sup C ext A {
    fun f(&self) -> Void { }
  }

  fun g(a: &dyn A) -> Void { a.f() }

  fun test_fn() -> Void {
    let s: Single[dyn A] = Single::new(C())
    let c = C()
    g(&c)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_abstract_type_held_through_a_generic_argument_in_a_body,
  SppAbstractTypeUseError, R"(
  cls A { }
  cls C[T] { t: T }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let c: Opt[C[A]] = None
  }
)");

// What a generic function returns or makes of its argument is a value: an abstract one, at the call or where made.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_abstract_type_returned_through_a_generic_function,
  SppAbstractTypeUseError, R"(
  cls A { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun make[T]() -> T { ret make[T]() }

  fun test_fn() -> Void {
    let a = make[A]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_abstract_type_made_through_a_generic_function,
  SppAbstractTypeUseError, R"(
  cls A { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> Void { }
  }

  fun build[T]() -> Void { let t = T() }

  fun test_fn() -> Void {
    build[A]()
  }
)");

// An abstract method named statically on a concrete type has no body to run: it compiled and ran the empty body
// (open-bugs #69). Through a receiver, "Self" or a generic parameter it is the override each class gives.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_invalid_static_call_of_an_abstract_method,
  SppFunctionCallAbstractFunctionError, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }

  fun test_fn() -> S32 {
    let b = B()
    ret A::f(&b)
  }
)");

// As a value named on a concrete type, an abstract method is the abstract method itself too: nothing resolves it again
// per receiver, so the call through the value ran the empty body.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_invalid_abstract_method_as_a_value,
  SppFunctionCallAbstractFunctionError, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }
  fun test_fn() -> S32 {
    let b = B()
    let g = A::f
    ret g(&b)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_invalid_abstract_method_called_through_parentheses,
  SppFunctionCallAbstractFunctionError, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }
  fun test_fn() -> S32 {
    let b = B()
    ret (A::f)(&b)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_invalid_abstract_method_passed_as_a_function_argument,
  SppFunctionCallAbstractFunctionError, R"(
  cls A { }
  cls B { }

  fun call[T](f: FunRef[(&T,), S32], a: &T) -> S32 { ret f(a) }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }

    !public
    fun g(&self) -> S32 { ret call(A::f, self) }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }

  fun test_fn() -> S32 {
    let b = B()
    ret b.g()
  }
)");

// "Self" is replaced by the class it names before the access is analysed, so both checks read it as "A" in "A"'s own
// blocks, and raised E49 for an override's route ("Self::f(self)" in a default method).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_valid_static_call_of_an_abstract_method_through_self, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }

    !public
    fun g(&self) -> S32 { ret Self::f(self) }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }

  fun test_fn() -> S32 {
    let b = B()
    ret b.g()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_valid_abstract_method_as_a_value_through_self, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }

    !public
    fun g(&self) -> S32 {
      let h = Self::f
      ret h(self)
    }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }

  fun test_fn() -> S32 {
    let b = B()
    ret b.g()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_valid_abstract_method_as_a_value_through_a_generic, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }
  fun k[T: A](t: &T) -> S32 {
    let h = T::f
    ret h(t)
  }

  fun test_fn() -> S32 {
    let b = B()
    ret k(&b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_valid_static_call_of_an_abstract_method_through_a_generic, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }

  fun k[T: A](t: &T) -> S32 { ret T::f(t) }

  fun test_fn() -> S32 {
    let b = B()
    ret k(&b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_valid_override_of_an_abstract_method_as_a_value, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }
  fun test_fn() -> S32 {
    let b = B()
    let g = B::f
    ret g(&b)
  }
)");

// Todo (red): "A::f" as a value is rejected (E49) when any overload of "f" is abstract, not only when the one picked
//  is: here the expected type picks the overload with a body. See "PostfixExpressionOperatorStaticMemberAccessAst::
//  _AnalyseTypeMember".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  DISABLED_test_valid_concrete_overload_of_an_abstract_method_as_a_value, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }

    !public
    !virtual_method
    fun f(&self, a: S32) -> S32 { ret 1 }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
    fun f(&self, a: S32) -> S32 { ret 6 }
  }

  fun test_fn() -> Void {
    let g: FunRef[(&A, S32), S32] = A::f
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_valid_default_method_calls_abstract_method_through_self, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }

    !public
    fun g(&self) -> S32 { ret self.f() }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }

  fun test_fn() -> S32 {
    let b = B()
    ret b.g()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_valid_override_called_statically_on_the_derived_type, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }

  fun test_fn() -> S32 {
    let b = B()
    ret B::f(&b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_valid_abstract_method_called_through_a_generic_receiver, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }

  fun call[T: A](t: &T) -> S32 {
    ret t.f()
  }

  fun test_fn() -> S32 {
    let b = B()
    ret call(&b)
  }
)");

// A fold through a concrete type checks each folded call's overload, as the
// call without ".." does: the abstract overload is not the one picked.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAbstract,
  test_valid_static_fold_call_picking_a_concrete_overload, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self) -> S32 { }

    !public
    !virtual_method
    fun f(&self, a: S32) -> S32 { ret a }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 5 }
  }

  fun t(..xs: S32) -> Void {
    let b = B()
    let r = A::f(&b, xs)..
  }

  fun test_fn() -> Void { t(1_s32, 2_s32) }
)");

// Each folded call still rejects the abstract overload when it picks it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAbstract,
  test_invalid_static_fold_call_picking_an_abstract_overload,
  SppFunctionCallAbstractFunctionError, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    !abstract_method
    fun f(&self, a: S32) -> S32 { }
  }

  sup B ext A {
    fun f(&self, a: S32) -> S32 { ret a }
  }

  fun t(..xs: S32) -> Void {
    let b = B()
    let r = A::f(&b, xs)..
  }

  fun test_fn() -> Void { t(1_s32, 2_s32) }
)");

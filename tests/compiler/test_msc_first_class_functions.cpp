#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  DISABLED_test_subroutine_lambda_as_value, R"(
  fun g(x: FunRef[(), StrView]) -> Void {
    let mut y = x()
    y = "Goodbye, World!"
  }

  fun f() -> Void {
    let p = || "string"
    g(p)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  DISABLED_test_subroutine_function_as_value, R"(
  fun h() -> StrView {
    ret "Hello, World!"
  }

  fun g(x: FunRef[(), StrView]) -> Void {
    let mut y = x()
    y = "Goodbye, World!"
  }

  fun f() -> Void {
    let p = h
    g(p)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  DISABLED_test_named_function_to_funref_variable_no_params, R"(
  fun h() -> StrView { ret "Hello, World!" }

  fun f() -> Void {
    let x: FunRef[(), StrView] = h
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  DISABLED_test_named_function_to_funref_variable_with_params, R"(
  fun h(a: S32) -> StrView { ret "Hello, World!" }

  fun f() -> Void {
    let x: FunRef[(S32,), StrView] = h
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  DISABLED_test_named_function_to_funref_variable_then_call, R"(
  fun h() -> StrView { ret "Hello, World!" }

  fun f() -> Void {
    let x: FunRef[(), StrView] = h
    let mut y = x()
    y = "Goodbye, World!"
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  DISABLED_test_named_function_as_funref_return_type, R"(
  fun h() -> StrView { ret "Hello, World!" }

  fun get() -> FunRef[(), StrView] { ret h }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  DISABLED_test_named_function_in_funref_array, R"(
  fun h() -> StrView { ret "Hello, World!" }

  fun f() -> Void {
    let arr: [FunRef[(), StrView]; 1_uz] = [h]
  }
)");

// The correct overload must be selected by matching the target `FunRef` type against each overload's
// mock supertype.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  DISABLED_test_overloaded_function_selected_by_funref_variable_type, R"(
  fun h() -> StrView { ret "no-args" }
  fun h(a: S32) -> StrView { ret "one-arg" }

  fun f() -> Void {
    let x: FunRef[(), StrView] = h
    let y: FunRef[(S32,), StrView] = h
  }
)");

// A named function bound to a variable and then passed on should keep working through the equality
// check (distinct from passing the bare name, which already works).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  DISABLED_test_named_function_via_typed_variable_as_argument, R"(
  fun h() -> StrView { ret "Hello, World!" }

  fun g(x: FunRef[(), StrView]) -> Void {
    let mut y = x()
    y = "Goodbye, World!"
  }

  fun f() -> Void {
    let x: FunRef[(), StrView] = h
    g(x)
  }
)");

// A closure borrowed as a concrete function type is that type's fat pointer: it is called through the borrow.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_closure_borrowed_as_fun_ref, R"(
  fun take(c: &FunRef[(), U32]) -> U32 {
    ret c()
  }

  fun f() -> Void {
    let x = 1_u32
    let c = |caps &x| { ret x + 1_u32 }
    let y = take(&c)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_closure_mutably_borrowed_as_fun_mut, R"(
  fun run(c: &mut FunMut[(), Void]) -> Void {
    c()
    c()
  }

  fun f() -> Void {
    let mut x = 1_s32
    let mut c = |caps &mut x| { x@ = 2_s32 }
    run(&mut c)
  }
)");

// The convention is still the parameter's: an immutable borrow cannot stand for a "&mut".
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFirstClassFunctions,
  test_invalid_closure_borrowed_as_mut_fun_mut,
  SppFunctionCallNoValidSignaturesError, R"(
  fun run(c: &mut FunMut[(), Void]) -> Void { }

  fun f() -> Void {
    let mut x = 1_s32
    let mut c = |caps &mut x| { x@ = 2_s32 }
    run(&c)
  }
)");

// The borrowed closure carries its captures into the call, beside another way to the same place.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFirstClassFunctions,
  test_invalid_closure_borrowed_as_fun_mut_beside_its_capture,
  SppMemoryOverlapUsageError, R"(
  fun run(c: &mut FunMut[(), Void], y: &mut S32) -> Void { }

  fun f() -> Void {
    let mut x = 1_s32
    let mut c = |caps &mut x| { x@ = 2_s32 }
    run(&mut c, &mut x)
  }
)");

// A borrowed "FunRef" is called as a "FunRef", not as the "FunMut" it extends (which needed a "&mut").
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_call_through_borrowed_fun_ref, R"(
  fun take(c: &FunRef[(), U32]) -> U32 {
    ret c()
  }
)");

// A functor's arguments are its method's parameters ("call_mut(&mut self, x: &mut S32)"), so one taking them as a tuple
// overrides nothing (E62). Until 2026-12-01 the "(&mut S32,)" spelling slipped past the check,
// and the call was emitted with the element loaded where its address was wanted: an invalid module.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFirstClassFunctions,
  test_invalid_user_callable_taking_a_tuple_of_borrows,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls Bumper { }
  sup Bumper ext FunMut[(&mut S32,), Void] {
    fun call_mut(&mut self, args: (&mut S32,)) -> Void { args.0@ += 1_s32 }
  }

  fun f() -> Void {
    let mut a = 1_s32
    let mut c = Bumper()
    c(&mut a)
  }
)");

// A function type over a pack ("FunRef[Tup[Ts], R]") takes its arguments as a variadic parameter, so a pack or a tuple
// spread into it binds the pack (E51 "too many arguments" until 2026-12-01, when it was one parameter "$0: Ts").
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_closure_called_through_a_function_type_over_a_pack, R"(
  fun apply[..Ts](f: FunRef[Tup[Ts], S32], ..xs: Ts) -> S32 { ret f(..xs) }

  fun g() -> Void {
    let a = apply(|x: S32, y: Bool| -> S32 { ret x }, 1_s32, true)
    let b = apply(|| -> S32 { ret 0_s32 })
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_closure_called_through_a_function_type_over_a_pack_with_a_tuple_spread, R"(
  fun apply[..Ts](f: FunRef[Tup[Ts], Void], t: Tup[Ts]) -> Void { f(..t) }

  fun g() -> Void {
    apply(|x: S32, y: Bool| { }, (1_s32, true))
  }
)");

// A variadic parameter of one element type takes any number of arguments, which no function type's "Args" says, so a
// variadic function fits no function type (it was accepted, then had no function to build: an internal error).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFirstClassFunctions,
  test_invalid_variadic_function_as_a_function_type_value,
  SppTypeMismatchError, R"(
  fun f(..xs: S32) -> S32 { ret 7_s32 }

  fun g() -> Void {
    let h: FunRef[(S32,), S32] = f
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFirstClassFunctions,
  test_invalid_variadic_function_passed_as_a_function_type,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f(..xs: S32) -> S32 { ret 7_s32 }
  fun apply(h: FunRef[(S32,), S32]) -> S32 { ret h(1_s32) }

  fun g() -> Void {
    let r = apply(f)
  }
)");

// Named as a value and called, a variadic function is still that function: its own signature is what the call reads.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_variadic_function_value_called_directly,
  R"(
  fun f(..xs: S32) -> S32 { ret 7_s32 }

  fun g() -> Void {
    let h = f
    let a = h(1_s32, 2_s32, 3_s32)
    let b = h()
  }
)");

// The same function's non-variadic sibling still fits a function type: only the variadic overload is refused.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_function_value_into_a_function_type_beside_a_variadic_function,
  R"(
  fun f(..xs: S32) -> S32 { ret 7_s32 }
  fun k(x: S32) -> S32 { ret x }
  fun apply(h: FunRef[(S32,), S32]) -> S32 { ret h(1_s32) }

  fun g() -> Void {
    let r = apply(k)
    let h: FunMov[(S32,), S32] = k
  }
)");

// A copy of a generic function is made from its whole signature, which
// nothing has worked out yet where its use is written first.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_generic_function_value_used_before_it_is_declared,
  R"(
  fun apply(h: FunRef[(U32,), U32]) -> U32 { ret h(4_u32) }
  fun g() -> Void { let r = apply(same) }
  fun same[T: Copy](t: T) -> T { ret t }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_generic_method_value_used_before_it_is_declared,
  R"(
  fun apply(h: FunRef[(&B[U32],), U32], b: &B[U32]) -> U32 { ret h(b) }
  fun g() -> Void {
    let b = B(v=3_u32)
    let r = apply(B[U32]::same, &b)
  }
  cls B[T] { !public v: T }
  sup [T: Copy] B[T] { !public fun same(&self) -> T { ret self.v } }
)");

// A "Void" argument has no parameter in the instance, so what follows it pairs with one fewer.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_generic_function_after_a_void_argument, R"(
  fun nothing() -> Void { }
  fun id[T](t: T) -> T { ret t }
  fun call[V](v: V, f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun f() -> Void { let x = call(nothing(), id) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_generic_functions_around_a_void_argument, R"(
  fun nothing() -> Void { }
  fun id[T](t: T) -> T { ret t }
  fun call[V](a: S32, v: V, f: FunRef[(S32,), S32], g: FunRef[(Bool,), Bool]) -> S32 { ret f(a) }
  fun f() -> Void { let x = call(3_s32, nothing(), id, id) }
)");

// An attribute's default is given to it as a written argument is.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_generic_function_as_an_attribute_default, R"(
  fun id[T](t: T) -> T { ret t }
  cls P { !public f: FunRef[(S32,), S32] = id }
  fun f() -> Void {
    let p = P()
    let x = (p.f)(1_s32)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFirstClassFunctions,
  test_valid_generic_function_as_a_generic_attribute_default, R"(
  fun id[T](t: T) -> T { ret t }
  cls P[U] { !public f: FunRef[(U,), U] = id }
  fun f() -> Void {
    let p = P[S32]()
    let x = (p.f)(1_s32)
    let q = P[Bool]()
  }
)");

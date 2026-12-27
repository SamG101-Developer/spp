#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_on_non_callable,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f() -> Void {
    5()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_too_many_args,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f() -> Void {
    f(5)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_arg_name,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f(a: S32) -> Void {
    f(a=1, b=2)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_name_missing,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f(a: S32, b: S32) -> Void {
    f(1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_name_missing_with_generic_type,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T](a: S32, b: T) -> Void {
    f(1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_arg_type_mismatch,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f(a: S32) -> Void {
    f("a")
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_missing_explicit_generic,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T](a: S32) -> Void {
    f(1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_generic_conflict,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T](a: T, b: T) -> Void {
    f(1, false)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_extra_generic,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T](a: T) -> Void {
    f[Bool, Bool](1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_generic_named,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T](a: T) -> Void {
    f[T=Bool, U=Bool](1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_generic_explicit_and_inferred,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T, U](a: T) -> Void {
    f[Bool](123)
  }
)");

// A concrete overload matches its argument exactly, and so beats a generic one ("test_msc_overload_ranks").
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_concrete_beats_generic, R"(
  fun f(a: S32) -> Bool { ret true }
  fun f[T](a: T) -> S32 {
    ret 1
  }

  fun g() -> Void {
    let r = f(1)
    let b: Bool = r
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_ambiguous_2,
  SppFunctionCallOverloadAmbiguousError, R"(
  fun f[T](a: T, b: S32) -> Void { }
  fun f[T](a: S32, b: T) -> Void { }

  fun g() -> Void {
    f(1, 2)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_no_params, R"(
  fun f() -> Void {
    f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_single_param, R"(
  fun f(a: S32) -> Void {
    f(1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_multiple_params, R"(
  fun f(a: S32, b: S32) -> Void {
    f(1, 2)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_generic, R"(
  fun f[T](a: T) -> Void {
    std::mem::ops::drop(a)
    f(1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_generic_multiple, R"(
  fun f[T, U](a: T, b: &U) -> Void {
    std::mem::ops::drop(a)
    f(1, "1")
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_generic_multiple_same_type, R"(
  fun f[T](a: T, b: T) -> Void {
    std::mem::ops::drop(b)
    std::mem::ops::drop(a)
    f(1, 2)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_generic_explicit, R"(
  fun f[T, U]() -> Void {
    f[S32, Str]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_generic_explicit_and_inferred, R"(
  fun f[T, U](a: T) -> Void {
    std::mem::ops::drop(a)
    f[U=Bool](123)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_coroutine_correct_pins, R"(
  cor c(a: &S32) -> Gen[S32] { }

  fun f() -> Void {
    let x = 123
    std::mem::ops::drop(c(&x))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_async_by_value, R"(
  fun a(b: S32) -> Void { }

  fun f() -> Void {
    let x = 123
    std::mem::ops::drop(async a(x))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_async_correct_pins, R"(
  fun a(b: &S32) -> Void { }

  fun f() -> Void {
    let x = 123
    let fut = async a(&x)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_call_with_member_access, R"(
  cls TestClass { }
  cls NewClass {
    !public t: TestClass
    !public u: TestClass
  }

  sup TestClass {
    !public fun f(self) -> Void {
    }
  }

  fun g(n: NewClass) -> Void {
    n.t.f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_call_with_member_access_2, R"(
  cls TestClass { }
  cls NewClass {
    !public t: TestClass
    !public u: TestClass
  }

  sup TestClass {
    !public fun f(self, t: TestClass) -> Void {
    }
  }

  fun g(n: NewClass) -> Void {
    n.t.f(n.u)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_call_with_member_access_3, R"(
  cls TestClass { }
  cls NewClass {
    !public t: TestClass
    !public u: TestClass
    !public v: TestClass
  }

  sup TestClass {
    !public fun f(self, t: TestClass) -> TestClass {
      ret t
    }
  }

  fun g(n: NewClass) -> Void {
    std::mem::ops::drop(n.t.f(n.u).f(n.v))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_call_with_superimposition, R"(
  cls TestClass { }
  sup TestClass {
    !virtual_method
    !public
    fun f(self) -> Void {
    }
  }

  cls TestClass2 { }
  sup TestClass2 ext TestClass {
    fun f(self) -> Void {
    }
  }

  fun g() -> Void {
    TestClass2().f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_folding_1, R"(
  fun f(a: S32) -> Bool {
    ret false
  }

  fun g() -> Void {
    let x = (1, 2, 3, 4)
    let mut y = f(x)..
  }
)");

// FIXED (the test itself leaked)
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_folding_2, R"(
  fun f(a: S32, b: S32) -> Void { }

  fun g() -> Void {
    let x = (1, 2, 3, 4)
    let y = (1, 2, 3, 4)
    let mut z = f(x, y)..
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_remove_parameter_for_void_substitution, R"(
  cls TestClass[T] { }

  sup [T] TestClass[T] {
    !public fun f(self, a: T) -> Void {
    }
  }

  fun g() -> Void {
    let x = TestClass[Void]()
    x.f()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_function_folding_2,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f(a: S32, b: S32) -> Void { }
  fun g() -> Void {
    let x = (1, 2, 3, false)
    let y = (1, 2, 3, false)
    f(x, y)..
  }
)");

// A fold is the tuple of its calls, which holds no borrow, as one written out does not.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_spread_moves_what_an_earlier_argument_read, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> (S32, S32) { ret (d.n, 2) }
  fun k(a: S32, b: S32, c: S32) -> S32 { ret a + b + c }
  fun f(d: D) -> S32 { ret k(d.n, ..eat(d)) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_spread_reads_what_an_earlier_argument_moved,
  SppUninitializedMemoryUseError, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> (S32, S32) { ret (d.n, 2) }
  fun two(n: S32) -> (S32, S32) { ret (n, 2) }
  fun k(d: D, a: S32, b: S32) -> S32 { ret d.n + a + b }
  fun f(d: D) -> S32 { ret k(d, ..two(d.n)) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_spread_moves_what_an_earlier_element_moved,
  SppUninitializedMemoryUseError, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> (S32, S32) { ret (d.n, 2) }
  fun f(d: D) -> (D, S32, S32) { ret (d, ..eat(d)) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_tuple_element_moves_what_an_earlier_one_read, R"(
  cls D { !public n: S32 }
  fun eat(d: D) -> (S32, S32) { ret (d.n, 2) }
  fun f(d: D) -> (S32, S32, S32) { ret (d.n, ..eat(d)) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_tuple_element_reads_what_an_earlier_one_moved,
  SppUninitializedMemoryUseError, R"(
  cls D { !public n: S32 }
  fun two(n: S32) -> (S32, S32) { ret (n, 2) }
  fun f(d: D) -> (D, S32, S32) { ret (d, ..two(d.n)) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_spread_of_a_temporary_by_borrow, R"(
  fun two() -> (S32, S32) { ret (1, 2) }
  fun k(a: S32, b: &S32, c: &S32) -> S32 { ret a + b@ + c@ }
  fun f() -> S32 { ret k(3, &..two()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_spread_of_a_temporary_at_comp_time, R"(
  cmp fun two() -> (S32, S32) { ret (1, 2) }
  cmp fun k(a: S32, b: S32) -> S32 { ret a + b }
  cmp x: S32 = k(..two())
  cmp y: (S32, S32, S32) = (5, ..two())
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_function_folding_yielding_borrows,
  SppSecondClassBorrowViolationError, R"(
  cls B { !public n: S32 }

  sup B {
    !public
    cor look(&self, x: S32) -> GenOnce[&S32] {
      gen &self.n
    }
  }

  fun f(b: &B) -> Void {
    let r = b.look((1, 2))..
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_function_folding_moving_objects,
  SppUninitializedMemoryUseError, R"(
  fun f(a: S32, b: Str) -> Void { }
  fun g() -> Void {
    let x = (1, 2, 3)
    let y = Str::from("hello world")
    std::mem::ops::drop(f(x, y)..)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_function_folding_copying_objects, R"(
  fun f(a: S32, b: USize) -> Void { }
  fun g() -> Void {
    let x = (1, 2, 3)
    let y = 0_uz
    std::mem::ops::drop(f(x, y)..)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_variadic_fixed_type, R"(
  fun g(a: &StrView, ..b: Bool) -> Void {
    ret
  }

  fun f() -> Void {
    g("hello", true, false, true, false)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_variadic_single_generic_type, R"(
  fun g[T](a: &StrView, ..b: T) -> Void {
    ret
  }

  fun f() -> Void {
    g("hello", 1, 2, 3, 4)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_variadic_mixed_generic_type, R"(
  fun g[..Ts](a: &StrView, ..b: Ts) -> Void {
    ret
  }

  fun f() -> Void {
    g("hello", 1, true, Str::from("world"))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_variadic_mixed_generic_type_no_leading_param, R"(
  fun h[..Ts](..a: Ts) -> Void {
    ret
  }

  fun f() -> Void {
    h(1, true, Str::from("world"))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_variadic_ordinary_generic_with_leading_param, R"(
  fun g[U](a: &StrView, ..b: U) -> Void {
    ret
  }

  fun f() -> Void {
    g("hello", false, false, true)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_variadic_generic_two_leading_params_single_arg, R"(
  fun g[..V](a: S32, b: S32, ..c: V) -> S32 {
    ret a
  }

  fun f() -> Void {
    std::mem::ops::drop(g(1, 2, 3))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_variadic_generic_single_arg_no_leading_param, R"(
  fun g[..Ts](..a: Ts) -> Void {
    ret
  }

  fun f() -> Void {
    g(1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_variadic_generic_used_and_returned, R"(
  fun pass_through[..Ts](..a: Ts) -> Tup[Ts] {
    ret (..a)
  }

  fun f() -> Void {
    let mut x = pass_through(1, true, Str::from("hi"))
    std::mem::ops::drop(x)
    x = (0, false, Str::from("bye"))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_variadic_given_no_args, R"(
  fun g(a: &StrView, ..b: Bool) -> Void {
    ret
  }

  fun f() -> Void {
    g("hello")
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_variadic_generic_given_no_args, R"(
  fun g[..Ts](a: &StrView, ..b: Ts) -> Void {
    ret
  }

  fun f() -> Void {
    g("hello")
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_variadic_generic_given_no_args_resolves_to_empty_tuple, R"(
  fun g[..Ts](a: &StrView, ..b: Ts) -> Tup[Ts] {
    ret (..b)
  }

  fun f() -> Void {
    let mut x = g("hello")
    x = ()
  }
)");

// Red: the tuple the variadic arguments collapse into is never memory-checked, so moving the same object into two
// variadic calls goes unreported. See the Todo in "fn_values.cpp".
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_variadic_pack_reuses_moved_argument,
  SppUninitializedMemoryUseError, R"(
  fun g[..Ts](..a: Ts) -> Void {
    ret
  }

  fun f() -> Void {
    let x = Str::from("hi")
    g(x)
    g(x)
    std::mem::ops::drop(x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_variadic_mixed_arg_types,
  SppFunctionCallNoValidSignaturesError, R"(
  fun g(a: &StrView, ..b: Bool) -> Void {
    ret
  }

  fun f() -> Void {
    g("hello", 1, true, Str::from("world"))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_keyword_args, R"(
  fun f(a: S32, b: S32) -> Void { }

  fun g() -> Void {
    f(a=1, b=2)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_keyword_args_out_of_order, R"(
  fun f(a: S32, b: S32) -> Void { }

  fun g() -> Void {
    f(b=2, a=1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_mixed_positional_and_keyword, R"(
  fun f(a: S32, b: S32) -> Void { }

  fun g() -> Void {
    f(1, b=2)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_optional_param_omitted, R"(
  fun f(a: S32, b: S32 = 5) -> Void { }

  fun g() -> Void {
    f(1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_optional_param_positional, R"(
  fun f(a: S32, b: S32 = 5) -> Void { }

  fun g() -> Void {
    f(1, 2)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_optional_param_by_name, R"(
  fun f(a: S32, b: S32 = 5) -> Void { }

  fun g() -> Void {
    f(1, b=2)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_ref_self_method, R"(
  cls TestClass { }
  sup TestClass {
    !public fun f(&self) -> Void { }
  }

  fun g(a: TestClass) -> Void {
    a.f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_mut_self_method, R"(
  cls TestClass {
    !public x: Bool
  }
  sup TestClass {
    !public fun f(&mut self) -> Void { self.x = true }
  }

  fun g(mut a: TestClass) -> Void {
    a.f()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_mut_self_method_on_immutable,
  SppInvalidMutationError, R"(
  cls TestClass {
    !public x: Bool
  }
  sup TestClass {
    !public fun f(&mut self) -> Void { self.x = true }
  }

  fun g(a: TestClass) -> Void {
    a.f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_genonce_auto_resume, R"(
  cor c() -> GenOnce[S32] { gen 1 }

  fun f() -> Void {
    let x: S32 = c()
  }
)");

// The frame of a GenOnce method is declared over the analysed receiver: one
// that opens scopes (a case, a block) is not analysed a second time.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_func_call_genonce_auto_resume_on_a_case_receiver, R"(
  cls A { }
  sup A {
    !public
    cor items(&self) -> GenOnce[S32] { gen 1 }
  }

  fun f(c: Bool) -> S32 {
    let a = A()
    let b = A()
    let v: S32 = (case c { a } else { b }).items()
    let w: S32 = { let x = A()
      x }.items()
    ret v + w
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_func_call_non_cmp_in_cmp_context,
  SppInvalidCompTimeOperationError, R"(
  fun g() -> Void { }

  cmp fun f() -> Void {
    g()
  }
)");

// A fold's arguments are analysed as written only to type them, in a scope the later stages skip, and a folded tuple
// that is not a name is evaluated once into a temporary. A "?" argument's scopes used to be opened again by each
// folded call, and the walks went into the wrong ones.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_folding_over_an_early_return, R"(
  fun f(a: S32) -> S32 { ret a }
  fun g(o: Opt[(S32, S32)]) -> Opt[S32] {
    let r = f(o?)..
    ret Some(val=r.0 + r.1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_folding_over_a_call, R"(
  fun f(a: S32, b: USize) -> S32 { ret a }
  fun t() -> (S32, S32, S32) { ret (1, 2, 3) }
  fun g() -> Void {
    let r = f(t(), 0_uz)..
  }
)");

// An argument that is not folded over is analysed once too, whether it is evaluated into a temporary (a call, an
// operator, an array) or left in each call (an index).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_folding_with_a_call_argument, R"(
  fun f(a: S32, b: S32) -> S32 { ret a }
  fun n() -> S32 { ret 1 }
  fun g(t: (S32, S32)) -> Void {
    let r = f(t, n())..
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_folding_with_an_operator_argument, R"(
  fun f(a: S32, b: S32) -> S32 { ret a }
  fun g(t: (S32, S32), x: S32) -> Void {
    let r = f(t, x + 1)..
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_folding_with_an_index_argument, R"(
  fun f(a: S32, b: &S32) -> S32 { ret a }
  fun g(t: (S32, S32), xs: [S32; 2_uz]) -> Void {
    let r = f(t, &xs[0_uz])..
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_folding_with_an_array_argument, R"(
  fun f(a: S32, b: [S32; 2_uz]) -> S32 { ret a }
  fun n() -> S32 { ret 1 }
  fun g(t: (S32, S32)) -> Void {
    let r = f(t, [n(), 2])..
    let s = f(t, [3; 2_uz])..
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_folding_nested_in_its_own_arguments, R"(
  fun f(a: S32, b: S32) -> S32 { ret a + b }
  fun g(t: (S32, S32)) -> Void {
    let r = f(f(f(t, 1).., 2).., 3)..
  }
)");

// An array is evaluated once, as any other argument, so the second call has nothing left to take.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_postfix_function_folding_taking_an_array_element_twice,
  SppUninitializedMemoryUseError, R"(
  fun f(a: S32, b: [Str; 1_uz]) -> S32 { ret a }
  fun g(t: (S32, S32)) -> Void {
    let r = f(t, [Str::from("a")])..
  }
)");

// A bare call's target (N2.10): a function found nearer than the module (a method of the type being extended) is not
// it, the module's function of that name is; a value declared nearer is called itself. Each target's result type
// differs, so the wrong one is a type mismatch.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_bare_call_from_a_same_named_method_calls_the_module_function, R"(
  fun same(x: S32) -> Bool { ret true }

  cls Thing { }

  sup Thing {
    fun same(&self) -> S32 {
      let b: Bool = same(1)
      ret 2
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_bare_call_of_a_closure_shadowing_a_module_function, R"(
  fun same(x: S32) -> Bool { ret true }

  fun f() -> Void {
    let same = |x: S32| -> S32 { ret x }
    let n: S32 = same(1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_bare_call_of_an_imported_generic_function, R"(
  use std::intrinsics::float_sqrt

  fun f() -> Void {
    let x: F64 = float_sqrt(2.0_f64)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_bare_call_of_same_module_overloads_and_generics, R"(
  fun over(x: S32) -> S32 { ret x }
  fun over(x: Bool) -> Bool { ret x }
  fun same_t[T](x: T) -> T { ret x }

  fun f() -> Void {
    let a: Bool = over(true)
    let b: S32 = over(1)
    let c: Bool = same_t(false)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_call_of_a_function_value_and_a_qualified_call, R"(
  fun plain(x: S32) -> S32 { ret x }

  fun f() -> Void {
    let fv = plain
    let a: S32 = fv(1)
    let b: Bool = std::intrinsics::float_sqrt(2.0_f64) == 1.0_f64
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_postfix_function_folding_with_is_binding_and, R"(
  fun f(a: Bool, b: S32) -> Void { }

  fun g() -> Void {
    let o = Some(val=1_s32)
    let t = (1, 2, 3)
    f(o is Some(val as x) and x > 0, t)..
  }
)");

// A chain of method calls holds each receiver once more per call, not twice: the copy of a receiver that is itself a
// method call, given to the next call as its "self", stands in for its own receiver with a position. Each call doubled
// the chain's tree (bug-hunt 36: 22 calls took 11 GB to compile); 30 would not finish.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_long_method_chain_is_linear, R"(
  fun f() -> U64 {
    let x = 1_u64
    ret x.add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64).add(1_u64)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_valid_named_argument_moves_what_an_earlier_one_read, R"(
  cls D { !public n: S32 }
  fun k(a: D, b: S32) -> S32 { ret a.n + b }
  fun q(a: S32, b: D) -> S32 { ret a + b.n }
  fun f(d: D) -> S32 { ret k(b=d.n, a=d) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorFunctionCallAst,
  test_invalid_named_argument_reads_what_an_earlier_one_moved,
  SppUninitializedMemoryUseError, R"(
  cls D { !public n: S32 }
  fun k(a: D, b: S32) -> S32 { ret a.n + b }
  fun q(a: S32, b: D) -> S32 { ret a + b.n }
  fun f(d: D) -> S32 { ret q(b=d, a=d.n) }
)");

#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_mutate_capture,
  SppInvalidMutationError, R"(
  fun f() -> Void {
    let a = 5_u32
    let x = |b: U32 caps a| { a = b }
    x(123_u32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_accessing_out_of_scope,
  SppIdentifierUnknownError, R"(
  fun f() -> Void {
    let a = 5_u32
    let x = || a
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_different_return_types,
  SppTypeMismatchError, R"(
  fun f() -> Void {
    let a = 5_u32
    let x = |caps a| case a < 5_u32 { ret true } else { ret 123 }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_move_pinned_by_ref,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun g(func: FunRef[(), U32]) -> Void { }

  fun f() -> Void {
    let a = Str::from("x")
    let x = |caps &a| 123_u32
    std::mem::ops::drop(a)
    g(x)
  }
)");

// A closure holding a borrow can be moved into a call, which hands the borrow on to whatever may keep the closure.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_holding_mut_moved_into_a_call, R"(
  fun g(func: FunMut[(), U32]) -> Void { }

  fun f() -> Void {
    let mut a = 5_u32
    let x = |caps &mut a| 123_u32
    g(x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_moving_what_a_closure_given_back_by_a_call_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun g(func: FunMut[(), U32]) -> FunMut[(), U32] { ret func }
  fun h(a: Str) -> Void { }

  fun f() -> Void {
    let mut a = Str::from("a")
    let x = |caps &mut a| 123_u32
    let mut k = g(x)
    h(a)
    let y = k()
  }
)");

// A copied capture still makes a FunMov: its environment is on the heap, and a FunRef is Copy and never dropped.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_copied_capture_is_not_fun_ref,
  SppFunctionCallNoValidSignaturesError, R"(
  fun g(func: FunRef[(), U32]) -> Void { }

  fun f() -> Void {
    let a = 5_u32
    let x = |caps a| a
    g(x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_type_mut,
  SppInvalidMutationError, R"(
  fun f() -> Void {
    let a = 5_u32
    let x: FunMut[(), U32] = |caps &mut a| 123_u32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_unknown_capture_variable,
  SppIdentifierUnknownError, R"(
  fun f() -> Void {
    let a = 5_u32
    let x = |b: U32 caps a, c| { b = a }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_with_capture_mov,
  SppUninitializedMemoryUseError, R"(
  fun f() -> Void {
    let a = Str::from("test")
    let x = |caps a| a
    let b = a
    std::mem::ops::drop(x)
    std::mem::ops::drop(b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_simple,
  R"(
  fun f() -> Void {
    let x = || 5_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_with_parameters,
  R"(
  fun f() -> Void {
    let x = |a: U32, b: U32| a + b
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_with_capture_mov,
  R"(
  fun f() -> Void {
    let a = 5_u32
    let x = |b: U32, c: U32 caps a| a + b + c
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_with_capture_ref,
  R"(
  fun f() -> Void {
    let a = 5_u32
    let x = |mut b: &U32 caps &a| { b = a }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_with_capture_mut,
  R"(
  fun f() -> Void {
    let mut a = 5_u32
    let x = |mut b: &mut U32 caps &mut a| { b = a }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_type_mov,
  R"(
  fun f() -> Void {
    let a = 5_u32
    let x: FunMov[(), U32] = |caps a| 123_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_type_mut,
  R"(
  fun f() -> Void {
    let mut a = 5_u32
    let x: FunMut[(), U32] = |caps &mut a| 123_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_type_ref,
  R"(
  fun f() -> Void {
    let a = 5_u32
    let x: FunRef[(), U32] = |caps &a| 123_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_no_capture_infers_fun_ref,
  R"(
  fun f() -> Void {
    let x: FunRef[(), U32] = || 5_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_multiple_mov_captures,
  R"(
  fun f() -> Void {
    let a = 5_u32
    let b = 6_u32
    let x: FunMov[(), U32] = |caps a, b| 123_u32
    let result = x()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_mixed_mov_and_ref_captures_infers_fun_mov,
  R"(
  fun f() -> Void {
    let a = 5_u32
    let b = 6_u32
    let x: FunMov[(), U32] = |caps a, &b| 123_u32
    let result = x()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_mixed_ref_and_mut_captures_infers_fun_mut,
  R"(
  fun f() -> Void {
    let a = 5_u32
    let mut b = 6_u32
    let x: FunMut[(), U32] = |caps &a, &mut b| 123_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_correct_return_type,
  R"(
  fun f() -> Void {
    let a = 5_u32
    let x = |caps a| a
    let mut y = x()
    y = 123_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_with_capture_mov_use_capture,
  R"(
  fun f() -> Void {
    let a = "test"
    let x = |caps a| a
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_call_fun_mov_twice,
  SppUninitializedMemoryUseError, R"(
  fun f() -> Void {
    let a = "test"
    let x = |caps a| a

    let z = x()
    let z = x()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_call_fun_mut_immutable,
  SppInvalidMutationError, R"(
  fun f() -> Void {
    let mut a = "test"
    let x = |caps &mut a| { }
    x()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_move_borrowed_capture,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun f() -> Void {
    let some_variable = Str::from("hello world")
    let x = |caps &some_variable| 123_u32
    let b = some_variable
    std::hints::black_box(&x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_use_moved_capture_as_borrow,
  SppUninitializedMemoryUseError, R"(
  fun g(x: &StrView) -> Void { }

  fun f() -> Void {
    let some_variable = Str::from("hello world")
    let x = |caps some_variable| 123_u32
    g(&some_variable)
    std::mem::ops::drop(x)
    std::mem::ops::drop(some_variable)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_containing_ret_statement,
  R"(
  fun f() -> Void {
    let a = 5_u32
    let x = |caps a| { ret a }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_containing_gen_expression,
  SppFunctionSubroutineContainsGenExpressionError, R"(
  fun f() -> Void {
    let a = 5_u32
    let x = |caps a| { gen a }
  }
)");

// Todo: back to SHOULD_PASS once coroutine closures are supported.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_containing_gen_expression,
  SppFeatureNotYetSupportedError, R"(
  fun f() -> Void {
    let a = 5_u32
    let x = cor |caps a| { gen a }
    std::mem::ops::drop(x)
  }
)");

// Todo: back to SppCoroutineContainsReturnStatementError once
//  coroutine closures are supported (refused before the "ret").
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_containing_ret_statement,
  SppFeatureNotYetSupportedError, R"(
  fun f() -> Void {
    let a = 5_u32
    let x = cor |caps a| { ret a }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_parameters_without_defaults,
  R"(
  fun f() -> Void {
    let x = |a: U32, b: U32| a
    std::mem::ops::drop(x(1_u32, 2_u32))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_move_of_a_value_borrowed_by_a_closure_held_elsewhere,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun hold[F: FunRef[(), U32]](f: F) -> F { ret f }

  fun f() -> Void {
    let a = Str::from("x")
    let handle = hold(|caps &a| 123_u32)
    std::mem::ops::drop(a)
    std::hints::black_box(&handle)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_move_of_a_value_borrowed_by_a_closure_wrapped_in_the_result,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun wrap[F: FunRef[(), U32]](f: F) -> Opt[F] { ret Some(val=f) }

  fun f() -> Void {
    let a = Str::from("x")
    let handle = wrap(|caps &a| 123_u32)
    std::mem::ops::drop(a)
    std::mem::ops::drop(handle)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_move_of_an_owned_result_of_a_call_given_a_borrowing_closure, R"(
  fun apply[R, F: FunMov[(), R]](f: F) -> R { ret f() }

  fun f() -> Void {
    let k = 3_s32
    let s = apply(|caps &k| { ret Str::from("s") })
    let t = s
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_unwrap_of_a_res_result_of_a_call_given_a_borrowing_closure, R"(
  fun apply_res[R, F: FunMov[(), R]](f: F) -> Res[R, Str] { ret Pass(val=f()) }

  fun f() -> Void {
    let k = 3_s32
    let r = apply_res(|caps &k| { ret k@ })
    let v = r.expect("x")
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_move_of_a_value_a_finished_call_borrowed_through_a_closure, R"(
  fun apply[R, F: FunMov[(), R]](f: F) -> R { ret f() }

  fun f() -> Void {
    let a = Str::from("x")
    let n = apply(|caps &a| { ret a.len() })
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_returning_a_closure_with_a_declared_function_return_type, R"(
  fun f() -> Void {
    let chooser = || -> std::function::FunMov[(), S32] { ret || -> S32 { ret 5 } }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_returning_a_closure_with_an_inferred_return_type, R"(
  fun f() -> Void {
    let chooser = || { ret || -> S32 { ret 5 } }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_nested_closure_captures_from_the_outer_closure, R"(
  fun f() -> Void {
    let n = 5
    let outer = |caps n| -> S32 {
      let inner = |caps n| -> S32 { ret n }
      ret inner()
    }
    let r = outer()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_triply_nested_closures, R"(
  fun f() -> Void {
    let n = 3
    let a = |caps n| -> S32 {
      let b = |caps n| -> S32 {
        let c = |caps n| -> S32 { ret n }
        ret c()
      }
      ret b()
    }
    let r = a()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_nested_closure_inside_a_method_resolves_self, R"(
  cls A { !public n: S32 }
  sup A {
    !public
    fun m(&self) -> A {
      let outer = || -> Self {
        let inner = || -> Self { ret A(n=2) }
        ret inner()
      }
      ret outer()
    }
  }
  fun f() -> Void {
    let a = A(n=1)
    let b = a.m()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_nested_closure_names_the_outer_closures_parameter, R"(
  fun f() -> Void {
    let outer = |x: S32| -> S32 {
      let inner = |caps x| -> S32 { ret x }
      ret inner()
    }
    let r = outer(7)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_inside_a_method_resolves_self, R"(
  cls A { !public n: S32 }
  sup A {
    !public
    fun m(&self) -> A {
      let f = || -> Self { ret A(n=2) }
      ret f()
    }
  }
  fun f() -> Void {
    let a = A(n=1)
    let b = a.m()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_owning_a_moved_capture_not_consumed, R"(
  fun f() -> Void {
    let s = Str::from("a")
    let x = |caps s| 1_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_parameter_not_consumed_expression_body, R"(
  fun f() -> Void {
    let x = |a: Str| 1_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_parameter_not_consumed_braced_body, R"(
  fun f() -> Void {
    let x = |a: Str| { 1_u32 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_parameter_not_consumed_ret_body, R"(
  fun f() -> Void {
    let x = |a: Str| { ret 1_u32 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_parameter_consumed_before_ret, R"(
  fun f() -> Void {
    let x = |a: Str| {
      ret 1_u32
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_moved_capture_not_consumed_by_body, R"(
  fun f() -> Void {
    let s = Str::from("a")
    let x = |caps s| 1_u32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureInGenericSup,
  test_valid_closure_reading_a_generic_field, R"(
  cls Box[T] { !public v: T }
  sup [T: std::copy::Copy] Box[T] ext std::copy::Copy { }
  sup [T: std::copy::Copy] Box[T] {
    !public fun get(self) -> T {
      let c = |x: Box[T]| -> T { ret x.v }
      ret c(self)
    }
  }
  fun f() -> Void {
    let a: S32 = Box(v=1).get()
  }
)");

// A closure held in an attribute is called as the value it is: the attribute names no method, so no receiver is added.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_call_a_closure_held_in_an_attribute, R"(
  cls H {
    !public f: std::function::FunRef[(S32,), S32]
  }

  fun g(h: &H) -> S32 {
    ret h.f(1_s32)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_reads_an_enclosing_comp_generic, R"(
  fun f[cmp n: S32]() -> S32 {
    let x = || -> S32 { ret n }
    ret x()
  }

  fun g() -> S32 {
    ret f[5]()
  }
)");

// A closure called where it is written ("(|| x)()") is a temporary callee: walked once, as the call's left side. Each
// test has a function after the call, as a scope walk left out of step showed up in the code walked after it.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_call_a_closure_in_place_as_a_statement, R"(
  fun f() -> Void {
    (|| 1_u32)()
  }

  fun g(b: Bool) -> Bool {
    ret b
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_call_a_closure_in_place_as_a_value, R"(
  fun f() -> U32 {
    let a = (|| 1_u32)()
    let b = (|x: U32| x + 1_u32)(a)
    ret (|| 2_u32)() + b + (|| 3_u32)()
  }

  fun g(b: Bool) -> Bool {
    ret b
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_call_a_closure_in_place_in_every_condition, R"(
  fun f() -> Void {
    loop (|| false)() { }
    loop (|| true)().not { }
    case (|| true)() { } else case (|| false)() { }
    case Some(val=3_u32) of {
      is Some[U32](val) and (|| true)() { }
      else { }
    }
    let b = true and (|| false)()
    let c = (|| 1_u32)() is U32()
  }

  fun g(b: Bool) -> Bool {
    ret b
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_call_a_closure_in_place_with_borrowed_captures, R"(
  fun f() -> U32 {
    let k = 4_u32
    let a = (|caps &k| k@ + 1_u32)()
    ret (|| (|| 5_u32)())() + a
  }

  fun g() -> U32 {
    let mut k = 4_u32
    (|caps &mut k| { k@ = 9_u32 })()
    ret k
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_call_a_closure_in_place_as_a_yield_and_an_index, R"(
  cor g() -> Gen[U32] {
    gen 0_u32 + (|| 5_u32)()
  }

  fun f() -> U32 {
    let v = [7_u32, 8_u32]
    ret v[(|| 1_uz)()]@
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_call_a_closure_in_place_body_uses_a_moved_parameter,
  SppUninitializedMemoryUseError, R"(
  fun eat(s: Str) -> Void { }

  fun f() -> Void {
    (|a: Str| { eat(a)
      eat(a) })(Str::from("x"))
  }
)");

// A closure called holds what it borrows while the call runs, as one passed as an argument does.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_call_a_closure_holding_mut_with_the_same_mut_argument,
  SppMemoryOverlapUsageError, R"(
  fun f() -> Void {
    let mut k = 4_u32
    let mut c = |y: &mut U32 caps &mut k| { y@ = 2_u32 }
    c(&mut k)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_call_a_closure_in_place_holding_mut_with_the_same_mut_argument,
  SppMemoryOverlapUsageError, R"(
  fun f() -> Void {
    let mut k = 4_u32
    (|y: &mut U32 caps &mut k| { y@ = 2_u32 })(&mut k)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_call_a_closure_with_an_argument_moving_its_borrowed_capture,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun eat(s: Str) -> Void { }

  fun f() -> Void {
    let s = Str::from("a")
    let c = |caps &s| { let n = s }
    c(eat(s))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_call_a_mut_closure_from_an_immutable_binding,
  SppInvalidMutationError, R"(
  fun f() -> Void {
    let mut k = 4_u32
    let c = |caps &mut k| { k@ = 1_u32 }
    c()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_call_a_closure_with_an_argument_copying_its_mut_capture, R"(
  fun f() -> Void {
    let mut k = 4_u32
    let mut c = |x: U32 caps &mut k| { k@ = x }
    c(k)
  }
)");

// An array of closures lays its element out as the closure's function type ("EnsureLlvmTypeComplete").
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_array_of_closures, R"(
  fun f() -> Void {
    let c = || 7_u32
    let a = [c]
    let b = [[c]]
    let r = [c; 3_uz]
  }
)");

// A value leaving its function carries no borrow of the frame: a closure capturing by borrow has its environment on
// the frame's stack, and a "FunRef" holding loans is copied out, which the move check does not see.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_return_a_closure_capturing_a_local_by_borrow,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun f() -> std::function::FunRef[(), U64] {
    let k = 5_u64
    ret |caps &k| k@
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_return_a_named_closure_capturing_a_local_by_borrow,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun f() -> std::function::FunRef[(), U64] {
    let k = 5_u64
    let c = |caps &k| k@
    ret c
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_return_an_object_holding_a_closure_capturing_a_local_by_borrow,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls W { !public f: std::function::FunRef[(), U64] }

  fun f() -> W {
    let k = 5_u64
    ret W(f=|caps &k| k@)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_return_a_closure_capturing_by_value, R"(
  fun f() -> std::function::FunMov[(), Str] {
    let s = Str::from("a")
    ret |caps s| s
  }
)");

// A holder of loans put whole into a tuple, array or object hands its loans to what holds the container.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_move_what_a_closure_in_a_tuple_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun eat(s: Str) -> Void { }

  fun f() -> Void {
    let s = Str::from("a")
    let c = |caps &s| { let n = s }
    let t = (c, 1_u8)
    eat(s)
    t.0()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_move_what_a_closure_in_an_object_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls W { !public f: std::function::FunRef[(), Void] }
  fun eat(s: Str) -> Void { }

  fun f() -> Void {
    let s = Str::from("a")
    let c = |caps &s| { let n = s }
    let w = W(f=c)
    eat(s)
    w.f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_call_closures_held_in_a_tuple_and_an_object, R"(
  cls W { !public f: std::function::FunRef[(), Void] }

  fun f() -> Void {
    let s = Str::from("a")
    let c = |caps &s| { let n = s }
    let t = (c, 1_u8)
    t.0()
    let w = W(f=c)
    w.f()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_move_what_a_closure_rebound_to_its_own_name_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun eat(s: Str) -> Void { }

  fun f() -> Void {
    let s = Str::from("a")
    let c = |caps &s| { let n = s }
    let c = c
    eat(s)
    c()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_move_what_a_closure_in_a_repeated_array_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun eat(s: Str) -> Void { }

  fun f() -> Void {
    let s = Str::from("a")
    let c = |caps &s| { let n = s }
    let a = [c; 2_uz]
    eat(s)
    let b = a
  }
)");

// A closure made into a "ret" leaves with what it borrows when what is returned can keep it: written there, made by an
// "async" call, or passed to a call returning it. A call that only runs it ("sum") keeps nothing.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_return_an_async_call_borrowing_a_local,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun read(s: &Str) -> Void { }

  fun f() -> Fut[Void] {
    let s = Str::from("a")
    ret async read(&s)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_return_a_call_keeping_a_closure_capturing_a_local_by_borrow,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun wrap(f: std::function::FunRef[(), U64]) -> std::function::FunRef[(), U64] { ret f }

  fun f() -> std::function::FunRef[(), U64] {
    let k = 5_u64
    ret wrap(|caps &k| k@)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_return_a_call_running_a_closure_capturing_a_local_by_borrow, R"(
  fun sum(f: std::function::FunRef[(), U64]) -> U64 { ret f() }

  fun f() -> U64 {
    let k = 5_u64
    ret sum(|caps &k| k@)
  }
)");

// A closure's value is returned whether or not it is written "ret": a generator borrowing its own by-value capture
// leaves it as surely as "ret walk(&s)" does (E2), as the capture dies when the call ends.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_expression_body_returns_a_generator_borrowing_its_own_capture,
  SppSecondClassBorrowViolationError, R"(
  cor walk(s: &Str) -> Gen[Str] {
    gen s.clone()
  }

  fun f() -> Void {
    let s: Str = Str::from("abc")
    let c = |caps s| walk(&s)
    let g = c()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_block_value_returns_a_generator_borrowing_its_own_capture,
  SppSecondClassBorrowViolationError, R"(
  cor walk(s: &Str) -> Gen[Str] {
    gen s.clone()
  }

  fun f() -> Void {
    let s: Str = Str::from("abc")
    let c = |caps s| { walk(&s) }
    let g = c()
  }
)");

// The same with the variable's type inferred from a call: the error's "type declared here" points at the "let" (its
// type, made by analysis, had no place in the source: "In generated code").
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_expression_body_returns_a_generator_borrowing_its_own_capture_of_an_inferred_type,
  SppSecondClassBorrowViolationError, R"(
  cor walk(s: &Str) -> Gen[Str] {
    gen s.clone()
  }

  fun f() -> Void {
    let s = Str::from("abc")
    let c = |caps s| walk(&s)
    let g = c()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_closure_block_value_returns_a_generator_borrowing_its_own_capture_of_an_inferred_type,
  SppSecondClassBorrowViolationError, R"(
  cor walk(s: &Str) -> Gen[Str] {
    gen s.clone()
  }

  fun f() -> Void {
    let s = Str::from("abc")
    let c = |caps s| { walk(&s) }
    let g = c()
  }
)");

// "&B::X" borrows "B::X", rather than naming the "X" of "&B".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_closure_parameter_borrowing_a_nested_type, R"(
  cls W { }
  cls B { }
  sup B { !public type X = W }
  fun f() -> Void {
    let c = |a: &B::X| 1_u32
    let w = W()
    let n = c(&w)
  }
)");

// A closure's own names hide the generics it inherits, rather than the reverse.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_parameter_named_as_a_comp_generic, R"(
  fun f[cmp n: U32]() -> U32 { ret (|n: U32| n)(9_u32) }

  fun g() -> Void {
    let a = f[4_u32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_capture_named_as_a_comp_generic, R"(
  fun f[cmp n: U32]() -> U32 {
    let n = 9_u32
    let c = |x: U32 caps n| x + n
    ret c(1_u32)
  }

  fun g() -> Void {
    let a = f[4_u32]()
  }
)");

// It was read as the generic, in silence.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClosureExpressionAst,
  test_invalid_uncaptured_local_named_as_a_comp_generic,
  SppIdentifierUnknownError, R"(
  fun f[cmp n: U32]() -> U32 {
    let n = 9_u32
    let c = |x: U32| x + n
    ret c(1_u32)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClosureExpressionAst,
  test_valid_body_value_for_a_declared_array_of_variants, R"(
  fun f() -> Void {
    let c = || -> [Opt[U32]; 2_uz] { [Some(val=1_u32), None] }
    let a = c()
  }
)");

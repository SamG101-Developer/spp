#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_res_non_generator_object,
  SppExpressionNotGeneratorError, R"(
  fun g() -> Str {
    ret "hello"
  }

  fun f() -> Void {
    let a = g()
    let b = a.res()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_res_mismatch_send_type,
  SppFunctionCallNoValidSignaturesError, R"(
  cor g() -> Gen[Yield=S32, Send=Str] {
    gen 1
  }

  fun f(c: S32) -> Void {
    let a = g()
    let b = a.res(123)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_res_missing_send_val,
  SppFunctionCallNoValidSignaturesError, R"(
  cor g() -> Gen[Yield=S32, Send=Str] {
    gen 1
  }

  fun f(c: S32) -> Void {
    let a = g()
    let b = a.res()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_res_extra_send_val,
  SppFunctionCallNoValidSignaturesError, R"(
  cor g() -> Gen[Yield=S32, Send=Void] {
    gen 1
  }

  fun f(c: S32) -> Void {
    let a = g()
    let b = a.res(123)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_valid_res_generator_object_mov, R"(
  cor g() -> Gen[Yield=S32, Send=Bool] {
    let sent = gen 1
  }

  fun f(mut c: S32) -> Void {
    let mut a = g()
    let mut b = a.res(false)
    c = case b of {
      is S32(..) { b }
      else { c }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_valid_res_generator_object_ref, R"(
  cor g() -> Gen[Yield=&S32, Send=Bool] {
    let sent = gen &1
  }

  fun f(mut c: &S32) -> Void {
    let mut a = g()
    let mut b = a.res(false)
    c = case b of {
      is &S32(..) { b }
      else { c }
    }
  }
)");

// "b" is handed the "&mut" the generator yielded, and gives it on to "c": the generator cannot be consumed while
// that borrow into it is held.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_res_generator_object_mut_consumed_while_its_yield_is_held,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor g() -> Gen[Yield=&mut S32, Send=Bool] {
    let sent = gen &mut 1
  }

  fun f(mut c: &mut S32) -> Void {
    let mut a = g()
    let mut b = a.res(false)
    c = case b of {
      is &mut S32(..) { b }
      else { c }
    }
    std::mem::ops::drop(a)
  }
)");

// A binding typed wider than the resume's result ("&Str or GenDone" into a
// variant with one more member) still holds the yielded borrow: the generator
// cannot be dropped while it is used.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_res_generator_dropped_while_a_wider_variant_holds_its_yield,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor g() -> Gen[Yield=&Str] { gen &Str::from("x") }

  fun f() -> Void {
    let mut a = g()
    let r: &Str or std::generator::GenDone or Bool = a.res()
    std::mem::ops::drop(a)
    let y = r
  }
)");

// The same holder, with the generator resumed again: the borrow it held is
// gone.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_res_generator_resumed_again_while_a_wider_variant_holds_its_yield,
  SppUninitializedMemoryUseError, R"(
  cor g() -> Gen[Yield=&Str] { gen &Str::from("x") }

  fun f() -> Void {
    let mut a = g()
    let r: &Str or std::generator::GenDone or Bool = a.res()
    let s = a.res()
    let y = r
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_valid_res_void_send_type, R"(
  cor g() -> Gen[Yield=S32] {
    gen 1
    gen 2
  }

  fun f() -> Void {
    let mut a = g()
    let b = a.res()
    let c = a.res()
    let d = b
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_valid_res_result_is_yield_type, R"(
  cor g() -> Gen[Yield=S32, Send=Bool] {
    let sent = gen 1
  }

  fun f() -> Void {
    let mut a = g()
    let b: S32 or std::generator::GenDone = a.res(false)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_res_result_type_mismatch,
  SppTypeMismatchError, R"(
  cor g() -> Gen[Yield=S32, Send=Bool] {
    gen 1
  }

  fun f() -> Void {
    let mut a = g()
    let b: StrView = a.res(false)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_res_on_immutable_generator,
  SppInvalidMutationError, R"(
  cor g() -> Gen[Yield=S32] {
    gen 1
  }

  fun f() -> Void {
    let a = g()
    let b = a.res()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_res_send_value_used_after_move,
  SppUninitializedMemoryUseError, R"(
  cor g() -> Gen[Yield=S32, Send=Str] {
    let sent = gen 1
  }

  fun f(s: Str) -> Void {
    let mut a = g()
    let x = a.res(s)
    let y = a.res(s)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_valid_loop_over_a_generator_yielding_an_optional, R"(
  cor g() -> Gen[Opt[S32]] {
    gen Some[S32](val=1)
    gen None
  }

  fun f() -> Void {
    loop x in g() {
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_valid_res_result_distinguishes_gen_done_from_a_yielded_none, R"(
  cor g() -> Gen[Opt[S32]] {
    gen None
  }

  fun f() -> Void {
    let mut a = g()
    let finished = case a.res() of {
      is std::generator::GenDone() { true }
      else { false }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_coroutine_yielding_gen_done,
  SppYieldTypeContainsGenDoneError, "Gen[S32 or std::generator::GenDone]", R"(
  cor g() -> Gen[S32 or std::generator::GenDone] {
    gen 1
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_loop_over_a_generator_yielding_gen_done,
  SppYieldTypeContainsGenDoneError, "g", R"(
  cls MyGen { }

  sup MyGen ext Gen[S32 or std::generator::GenDone] { }

  fun f(g: MyGen) -> Void {
    loop x in g { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_valid_res_on_an_early_return, R"(
  fun f(o: Opt[Gen[S32]]) -> Opt[S32] {
    let x = o?.res()
    ret None
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_valid_res_on_a_block, R"(
  cor g() -> Gen[S32] {
    gen 1
  }

  fun f() -> Void {
    let mut a = g()
    let x = { a }.res()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_private_field_in_send_argument,
  SppAccessViolationError, R"(
  cls A {
    !private a: S32
  }

  cor g() -> Gen[S32, S32] {
    let s = gen 1
  }

  fun f(a: A) -> Void {
    let mut c = g()
    let x = c.res(a.a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_direct_send_call,
  SppAccessViolationError, R"(
  cor g() -> Gen[S32, S32] {
    let s = gen 1
  }

  fun f() -> Void {
    let mut c = g()
    let x = c.send(1)
  }
)");

// Resuming needs only a "&mut" of the generator, so a "&mut" borrow of one can be resumed; a "&" borrow cannot.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_valid_res_through_a_mut_borrow, R"(
  fun f(g: &mut Gen[S32]) -> Void {
    let x = g.res()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_invalid_res_through_an_immutable_borrow,
  SppInvalidMutationError, R"(
  fun f(g: &Gen[S32]) -> Void {
    let x = g.res()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_valid_res_sending_through_a_mut_borrow, R"(
  fun f(g: &mut Gen[S32, Bool]) -> Void {
    let x = g.res(true)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstPostfixExpressionOperatorResumeCoroutineAst,
  test_valid_loop_over_a_mut_borrowed_generator, R"(
  fun f(g: &mut Gen[S32]) -> Void {
    loop x in g { }
  }
)");

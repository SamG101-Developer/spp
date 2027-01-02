#include "test_macros.hpp"

import spp.codegen.llvm_ctx;
import spp.utils.ice;
import spp.utils.types;
import llvm;

// "Void" is a zero-sized type with one value: it lowers to "{}", so a "Void" place has an address and a "Void" value can
// be stored, merged, captured and held in memory like any other. Only a function's return is llvm "void". One test per
// path that once made an llvm "void" value (note "void-is-zero-sized").

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_assign_a_void, R"(
  fun v() -> Void { }
  fun f() -> Void {
    let mut x = v()
    x = v()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_closure_capturing_a_void_by_move, R"(
  fun v() -> Void { }
  fun f() -> Void {
    let x = v()
    let c = |caps x| x
    let y = c()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_closure_capturing_a_void_by_borrow, R"(
  fun v() -> Void { }
  fun f() -> Void {
    let x = v()
    let c = |caps &x| 1_s32
    let y = c()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_borrowed_self_method_on_a_void, R"(
  fun v() -> Void { }
  fun f() -> Void { let s = v().clone() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_borrowed_self_method_through_a_generic_at_void, R"(
  fun v() -> Void { }
  fun c[T: std::clone::Clone](x: T) -> T { ret x.clone() }
  fun f() -> Void { let y = c(v()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_borrow_of_a_void_to_a_generic_borrow_param, R"(
  fun v() -> Void { }
  fun r[T](x: &T) -> Void { }
  fun f() -> Void {
    let x = v()
    r(&x)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_mut_borrow_of_a_void_to_a_generic_borrow_param, R"(
  fun v() -> Void { }
  fun w[T](x: &mut T, y: T) -> Void { x@ = y }
  fun f() -> Void {
    let mut x = v()
    w(&mut x, v())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_borrow_of_a_void_parameter, R"(
  fun r(x: &Void) -> Void { }
  fun v() -> Void { }
  fun g(x: Void) -> Void { r(&x) }
  fun f() -> Void { g(v()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_swap_two_void_places, R"(
  fun v() -> Void { }
  fun f() -> Void {
    let mut a = v()
    let mut b = v()
    std::mem::ops::swap(&mut a, &mut b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_replace_a_void_place, R"(
  fun v() -> Void { }
  fun f() -> Void {
    let mut a = v()
    let old = std::mem::ops::replace(&mut a, v())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_generator_of_void, R"(
  fun v() -> Void { }
  cor g() -> Gen[Void] {
    gen v()
    gen v()
  }
  fun f() -> Void {
    let mut it = g()
    let y = it.res()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_vec_of_void, R"(
  fun v() -> Void { }
  fun f() -> Void {
    let mut xs = Vec[Void]()
    xs.append(v())
    xs.append(v())
    let n = xs.len()
    let x = xs.index_ref(0_uz)
    loop y in xs.iter_mov() { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_array_of_void_indexed_and_iterated, R"(
  fun v() -> Void { }
  fun f() -> Void {
    let a = [v(), v(), v()]
    let n = a.len()
    loop y in a.iter_mov() { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_case_pattern_binding_a_void_field, R"(
  fun v() -> Void { }
  cls Box[T] { !public a: T }
  fun f() -> Void {
    let b = Box[Void](a=v())
    case b of {
      is Box[Void](a) { let c = a }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_case_branches_ending_in_statements_as_a_value, R"(
  fun f(b: Bool) -> Void {
    let x = case b { let y = 1_s32 } else { let z = 2_s32 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_block_ending_in_a_statement_assigned, R"(
  fun v() -> Void { }
  fun f() -> Void {
    let mut x = v()
    x = { let y = 1_s32 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_void_attribute_between_others, R"(
  fun v() -> Void { }
  cls P {
    !public a: S32
    !public b: Void
    !public c: U8
  }
  fun f() -> Void {
    let p = P(a=1_s32, b=v(), c=2_u8)
    let a = p.a
    let b = p.b
    let c = p.c
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_void_through_an_intrinsic_taking_it_by_value, R"(
  fun v() -> Void { }
  fun f() -> Void { std::hints::black_box(v()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_cmp_fun_with_a_void_param, R"(
  cmp fun cv() -> Void { }
  cmp fun g(x: Void) -> S32 { ret 1_s32 }
  cmp k: S32 = g(cv())
)");

// The builder checks every instruction it inserts: one handling an llvm "void" value stops as an internal error at
// once, rather than as a crash or invalid IR further on.
TEST(VoidZeroSized, test_builder_refuses_a_void_value) {
  auto context = llvm::LLVMContext();
  auto ctx = spp::codegen::LlvmCtx(context);
  ctx.Module = spp::MakeUnique<llvm::Module>("void_check", context);
  const auto void_ty = llvm::Type::getVoidTy(context);
  const auto fn = llvm::Function::Create(
    llvm::FunctionType::get(void_ty, false), llvm::GlobalValue::ExternalLinkage, "f", *ctx.Module);
  ctx.Builder.SetInsertPoint(llvm::BasicBlock::Create(context, "entry", fn));
  EXPECT_THROW(ctx.Builder.CreatePHI(void_ty, 0), spp::InternalCompilerError);
  EXPECT_THROW(ctx.Builder.CreateRet(llvm::ConstantStruct::get(llvm::StructType::get(context), {})),
    spp::InternalCompilerError);
}

// A parameter written "Void" keeps its place among the others, and only a "Void" argument fills it (bug 175).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_void_argument_before_another, R"(
  fun nothing() -> Void { }
  fun call(v: Void, a: S32) -> S32 { ret a }
  fun f() -> Void { let r = call(nothing(), 5_s32) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_void_argument_between_others, R"(
  fun nothing() -> Void { }
  fun call(a: S32, v: Void, b: S32) -> S32 { ret a * 10_s32 + b }
  fun f() -> Void { let r = call(1_s32, nothing(), 2_s32) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_void_argument_before_a_pack, R"(
  fun nothing() -> Void { }
  fun call(v: Void, a: S32, ..xs: S32) -> S32 { ret a * 10_s32 + xs.1 }
  fun f() -> Void { let r = call(nothing(), 1_s32, 7_s32, 2_s32) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_void_argument_by_keyword, R"(
  fun nothing() -> Void { }
  fun call(v: Void, a: S32) -> S32 { ret a }
  fun f() -> Void { let r = call(a=5_s32, v=nothing()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_void_argument_before_a_default, R"(
  fun nothing() -> Void { }
  fun call(v: Void, a: S32, b: S32 = 3_s32) -> S32 { ret a * 10_s32 + b }
  fun f() -> Void { let r = call(nothing(), 1_s32) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_void_argument_of_a_method, R"(
  fun nothing() -> Void { }
  cls A { !public k: S32 }
  sup A { !public fun call(&self, v: Void, a: S32) -> S32 { ret self.k + a } }
  fun f() -> Void { let r = A(k=1_s32).call(nothing(), 5_s32) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_generic_function_after_a_written_void_parameter, R"(
  fun nothing() -> Void { }
  fun id[T](t: T) -> T { ret t }
  fun call(v: Void, f: FunRef[(S32,), S32]) -> S32 { ret f(8_s32) }
  fun f() -> Void { let r = call(nothing(), id) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_void_parameter_left_out, R"(
  fun nothing() -> Void { }
  fun call(v: Void, a: S32) -> S32 { ret a }
  fun f() -> Void { let r = call(5_s32) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  VoidZeroSized,
  test_invalid_value_for_a_void_parameter,
  SppFunctionCallNoValidSignaturesError, R"(
  fun nothing() -> Void { }
  fun call(v: Void, a: S32) -> S32 { ret a }
  fun f() -> Void { let r = call(1_s32, 5_s32) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  VoidZeroSized,
  test_invalid_value_for_a_void_parameter_by_keyword,
  SppFunctionCallNoValidSignaturesError, R"(
  fun nothing() -> Void { }
  fun call(v: Void, a: S32) -> S32 { ret a }
  fun f() -> Void { let r = call(v=1_s32, a=5_s32) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  VoidZeroSized,
  test_invalid_only_the_void_argument_given,
  SppFunctionCallNoValidSignaturesError, R"(
  fun nothing() -> Void { }
  fun call(v: Void, a: S32) -> S32 { ret a }
  fun f() -> Void { let r = call(nothing()) }
)");

// A "Void" parameter is none, so overloads that differ by one only are the same function twice (bug 176).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  VoidZeroSized,
  test_invalid_overloads_differing_by_a_void_parameter,
  SppFunctionPrototypeConflictError, R"(
  fun nothing() -> Void { }
  fun call(v: Void, a: S32) -> S32 { ret a }
  fun call(a: S32) -> S32 { ret a }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  VoidZeroSized,
  test_invalid_overloads_differing_by_a_void_parameter_declared_second,
  SppFunctionPrototypeConflictError, R"(
  fun nothing() -> Void { }
  fun call(a: S32) -> S32 { ret a }
  fun call(v: Void, a: S32) -> S32 { ret a }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  VoidZeroSized,
  test_invalid_overloads_of_only_a_void_parameter_and_none,
  SppFunctionPrototypeConflictError, R"(
  fun nothing() -> Void { }
  fun call(v: Void) -> S32 { ret 1_s32 }
  fun call() -> S32 { ret 2_s32 }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  VoidZeroSized,
  test_invalid_overloads_with_the_void_parameter_moved,
  SppFunctionPrototypeConflictError, R"(
  fun nothing() -> Void { }
  fun call(a: S32, v: Void) -> S32 { ret a }
  fun call(v: Void, a: S32) -> S32 { ret a }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  VoidZeroSized,
  test_invalid_methods_differing_by_a_void_parameter,
  SppFunctionPrototypeConflictError, R"(
  fun nothing() -> Void { }
  cls A { }
  sup A {
    !public fun call(&self, v: Void) -> S32 { ret 1_s32 }
    !public fun call(&self) -> S32 { ret 2_s32 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_overloads_differing_by_more_than_a_void_parameter, R"(
  fun nothing() -> Void { }
  fun call(v: Void, a: S32) -> S32 { ret a }
  fun call(a: Bool) -> S32 { ret 9_s32 }
  fun f() -> Void { let r = call(nothing(), 5_s32) * 10_s32 + call(true) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_overloads_differing_by_a_borrowed_void, R"(
  fun nothing() -> Void { }
  fun call(v: &Void) -> S32 { ret 1_s32 }
  fun call() -> S32 { ret 2_s32 }
  fun f() -> Void { let r = call() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  VoidZeroSized,
  test_valid_methods_differing_by_a_generic_parameter, R"(
  fun nothing() -> Void { }
  cls A[T] { !public k: S32 }
  sup [T] A[T] {
    !public fun m(&self, t: T) -> S32 { ret 1_s32 }
    !public fun m(&self) -> S32 { ret 2_s32 }
  }
  fun f() -> Void { let r = A[S32](k=1_s32).m(5_s32) * 10_s32 + A[S32](k=1_s32).m() }
)");

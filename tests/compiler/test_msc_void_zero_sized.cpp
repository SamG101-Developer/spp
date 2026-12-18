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

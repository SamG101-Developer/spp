module;
#include <spp/macros.hpp>
#include <spp/codegen/llvm_passes.hpp>

module spp.codegen.llvm_fn_impls;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.drop_utils;
import spp.analyse.utils.dyn_dispatch;
import spp.analyse.utils.type_members;
import spp.analyse.utils.type_predicates;
import spp.asts.ast_kind;
import spp.asts.boolean_literal_ast;
import spp.asts.coroutine_prototype_ast;
import spp.asts.expression_ast;
import spp.asts.function_parameter_ast;
import spp.asts.function_parameter_group_ast;
import spp.asts.function_parameter_self_ast;
import spp.asts.function_parameter_variadic_ast;
import spp.asts.function_prototype_ast;
import spp.asts.gen_expression_ast;
import spp.asts.generic_argument_ast;
import spp.asts.generic_argument_group_ast;
import spp.asts.identifier_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.type_identifier_ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_alloca;
import spp.codegen.llvm_cfi;
import spp.codegen.llvm_coerce;
import spp.codegen.llvm_coros;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_drop;
import spp.codegen.llvm_fn;
import spp.codegen.llvm_layout;
import spp.codegen.llvm_mangle;
import spp.codegen.llvm_size;
import spp.codegen.llvm_target;
import spp.codegen.llvm_type;
import spp.codegen.llvm_variant;
import spp.utils.features;
import spp.utils.ice;
import spp.utils.interner;
import spp.utils.types;
import spp.utils.uid;
import llvm;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp, Ice);
use_alias(spp, Vec);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, U64Of);
use_alias(spp::analyse::scopes, VariableSymbol);
use_alias(spp::asts, Ast);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FunctionParameterAst);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts, GenExpressionAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, TypeAst);
use_alias(spp::asts, TypeIdentifierAst);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);
use_alias(spp::codegen::fn_impls, AtomicRmwOp);
use_alias(spp::codegen::fn_impls, BinOp);
use_alias(spp::codegen::fn_impls, ConvOp);
use_alias(spp::codegen::fn_impls, UnOp);

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"

namespace spp::codegen::fn_impls {
  /// Yield "value", already lowered, from the builtin coroutine being
  /// emitted: what its "GenOnce" lowering returns (a borrow handed out by a
  /// forwarding or narrowing builtin).
  static auto YieldRaw(
    llvm::Value *value, ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> void;
  namespace {
    /// [CHECKED]
    /// The runtime checks the compiler emits. The numbers are
    /// the runtime's own (SPPC_CHECK_* enum), which names each
    /// check in its report.
    enum class RuntimeCheck : std::uint32_t {
      Index = 1,
      Conversion = 2,
      GeneratorSend = 3,
      SliceOrder = 4,
      SliceEnd = 5,
      FloatToInt = 6,
      FfiUnwind = 7,
      SignedAdd = 0x10,
      UnsignedAdd = 0x11,
      SignedSub = 0x12,
      UnsignedSub = 0x13,
      SignedMul = 0x14,
      UnsignedMul = 0x15,
      DivideByZero = 0x16,
      RemainderByZero = 0x17,
      SignedDiv = 0x18,
      ShiftDistance = 0x19,
      FloatInvalid = 0x20,
      FloatDivideByZero = 0x21,
      FloatOverflow = 0x22,
      FloatNotFinite = 0x23,
    };

    /// What a float check reports it was computing ("a"; the
    /// runtime names it, beside the width as "b"), as the crash
    /// path cannot format a float to show the operands.
    enum class FloatOp : std::uint64_t {
      Add = 1, Sub = 2, Mul = 3, Div = 4, Rem = 5, Sqrt = 6, Convert = 7,
      Exp = 8, Exp2 = 9, Exp10 = 10, Log = 11, Log2 = 12, Log10 = 13, Sin = 14,
      Cos = 15, Tan = 16, Asin = 17, Acos = 18, Atan = 19, Atan2 = 20,
      Sinh = 21, Cosh = 22, Tanh = 23, Pow = 24,
    };
  }

  /// Fail a runtime check, terminating the current block. Every
  /// failed check ends the process through 1 unified runtime
  /// call "sppc_check_failed", which reports the check by name
  /// with the values given and prints a backtrace with "_exit"
  /// (no allocation, no signal handler, etc).
  static auto EmitCheckFailed(
    LlvmCtx *const ctx, const RuntimeCheck check,
    llvm::Value *a = nullptr, llvm::Value *b = nullptr) -> void;

  /// Fail the check unless "value", truncated toward zero, is
  /// in the integer type's range: anything else (too large,
  /// an infinity, NaN) is poison to "fptosi"/"fptoui", so it
  /// aborts like an overflowing "+" rather than converting to
  /// a value llvm may assume is anything. The bounds are the
  /// powers of two around the range, exact in every float
  /// format unless past its largest, where they round to an
  /// infinity and the lower compare is made strict to keep
  /// that infinity out.
  static auto EmitFloatToIntCheck(
    LlvmCtx *const ctx, llvm::Value *value, llvm::Type const *int_ty, const bool is_signed) -> void;

  /// Emit a shift, failing the check if the distance reaches the
  /// operand's width (llvm's shifts poison there; S++ aborts, as
  /// an overflowing "+" does). The distance is its own integer
  /// type ("bit_shl[T, U]"): it is checked at that width, then
  /// narrowed to the operand's, which llvm requires and which is
  /// lossless once it is below the width.
  static auto EmitCheckedShift(
    LlvmCtx *ctx, const BinOp op,
    llvm::Value *a, llvm::Value *b) -> llvm::Value*;

  /// A saturating shift left that is defined at every distance.
  /// "llvm.sshl.sat" and "llvm.ushl.sat" poison at or past the
  /// width, as a bare shift does; there every set bit is shifted
  /// out, so the result is the bound on the value's side (0 stays
  /// 0). The intrinsic is given a distance in range regardless.
  static auto EmitSaturatingShift(
    LlvmCtx *ctx, const bool is_signed, llvm::Value *a, llvm::Value *b) -> llvm::Value*;

  /// The lowest level part of an arithmetic operation, with
  /// additional information for if it overflowed or not. This
  /// flows up to all math calling functions.
  static auto EmitOverflowPair(
    LlvmCtx *ctx, const BinOp op,
    llvm::Value *a, llvm::Value *b)
    -> spp::Pair<llvm::Value*, llvm::Value*>;

  /// All math operations in S++ are checked, in debug and
  /// release mode; no wrapping or no undefined behaviour. This
  /// is to enforce maximum safety.
  static auto EmitCheckedArith(
    LlvmCtx *ctx, const BinOp op,
    llvm::Value *a, llvm::Value *b) -> llvm::Value*;

  /// Whether float operations are checked ("[binary.codegen]
  /// float_checks").
  static auto FloatChecksOn() -> bool;

  /// What a checked float operation stops on, branch-free: a result
  /// that is not finite (a NaN or an infinity, so an invalid
  /// operation, a division by zero or an overflow). Whatever the
  /// operands were: a NaN or an infinity going in stops it too, so a
  /// value made non-finite on purpose goes through the "*_ieee"
  /// forms, as a deliberately wrapped integer goes through
  /// "*_wrapping".
  static auto EmitFloatNotFinite(
    LlvmCtx *ctx, llvm::Value *result) -> llvm::Value*;

  /// Check a float result: one hot test, the result not finite, to a
  /// cold block naming the exception: invalid for a NaN, division by
  /// zero where "by_zero" holds (built there: a division by zero, a
  /// pole such as "log(0)"; null for an operation without one), else
  /// overflow. Leaves the builder past the check.
  static auto EmitFloatCheck(
    LlvmCtx *ctx, FloatOp op, llvm::function_ref<llvm::Value*()> by_zero,
    llvm::Value *result) -> void;

  /// A float "+", "-", "*", "/" or "%", checked as above when
  /// float checks are on, else IEEE's.
  static auto EmitCheckedFloatArith(
    LlvmCtx *ctx, BinOp op, llvm::Value *a, llvm::Value *b) -> llvm::Value*;

  /// Whether a conversion can make an infinity from a finite
  /// value: a float narrowed to another float, or an integer whose
  /// magnitude can reach past the float's largest exponent ("U16"
  /// into "F16", "U128" into "F32"). An "F8" is encoded saturating
  /// (an integer type), so it is not one.
  static auto ConversionCanOverflow(
    ConvOp op, llvm::Type const *src_ty, llvm::Type const *dest_ty) -> bool;

  /// A division or remainder, checked as "+" is: it aborts only
  /// when the true result does not exist or does not fit. A zero
  /// divisor fails, and so does the signed "MIN / -1", whose
  /// quotient is one past the maximum. Its remainder is 0, which
  /// fits, so "srem" is given a divisor of 1 there (any "x % -1"
  /// is 0) rather than failing; a bare "srem" is UB for it.
  static auto EmitCheckedDivRem(
    LlvmCtx *ctx, const BinOp op,
    llvm::Value *a, llvm::Value *b) -> llvm::Value*;

  /// The format an "F8" is stored in, FP8 E4M3, as llvm's
  /// arbitrary float conversions name it.
  static auto F8Format(LlvmCtx *ctx) -> llvm::Value*;

  /// An "F8" (its bits, an "i8") as the float "dest_ty". llvm
  /// decodes one to an "f32" on every target, and every "F8" is
  /// exact in every wider format, so the rest is an exact cast.
  static auto EmitF8Decode(
    LlvmCtx *ctx, llvm::Value *bits, llvm::Type *dest_ty) -> llvm::Value*;

  /// The float "value" as an "F8": rounded to nearest, ties to
  /// even, saturating (E4M3 has no infinity: past 448 is 448).
  /// llvm encodes one from an "f32" on every target. A wider
  /// float is narrowed to an "f32" rounding to odd first (toward
  /// zero, the lowest bit set if inexact): rounding to nearest
  /// there would round twice, and a value just short of an E4M3
  /// tie could land on it.
  static auto EmitF8Encode(
    LlvmCtx *ctx, llvm::Value *value) -> llvm::Value*;

  /**
   * Whether a conversion is defined for a source and destination pair.
   *
   * @n
   * Each of these operations is only meaningful over part of the space of type pairs - a truncation has to narrow, an
   * extension has to widen, a bit cast has to keep the size - and llvm rejects an instruction built outside it.
   *
   * @param op The conversion being built.
   * @param src The type being converted from.
   * @param dst The type being converted to.
   * @return Whether @p op is defined from @p src to @p dst .
   */
  static auto ConvOpIsDefined(
    const ConvOp op,
    llvm::Type const *src,
    llvm::Type const *dst)
    -> bool;

  /// The address "at" elements of "elem_ty" (bytes by default) into
  /// what parameter "param" (a "&NonNull[T]" or "&mut NonNull[T]")
  /// points to: the borrow, the pointer it borrows, then the offset.
  static auto MemOpsAddress(
    spp::analyse::scopes::ScopeManager *sm,
    spp::asts::FunctionParameterAst const &param,
    llvm::Value *at,
    spp::codegen::LlvmCtx *ctx,
    const spp::StrView name,
    llvm::Type *elem_ty = nullptr)
    -> llvm::Value*;

  /// The value of the by-value parameter "param", of LLVM type "ty".
  static auto MemOpsValue(
    spp::analyse::scopes::ScopeManager *sm,
    spp::asts::FunctionParameterAst const &param,
    llvm::Type *ty,
    spp::codegen::LlvmCtx *ctx,
    const spp::StrView name)
    -> llvm::Value*;

  /// The value the comp generic parameter "name" is bound to in this
  /// instantiation (an atomic ordering, a lane count, ...).
  static auto CompParamU64(
    spp::analyse::scopes::ScopeManager const *sm,
    spp::Str const &name)
    -> std::uint64_t;
}

/// [CHECKED]
auto spp::codegen::fn_impls::EmitCheckFailed(
  LlvmCtx *const ctx, const RuntimeCheck check,
  llvm::Value *a, llvm::Value *b) -> void {
  // Get the module and create some predefined types that will
  // be reused through this function.
  const auto mod = ctx->Builder.GetInsertBlock()->getParent()->getParent();
  const auto i32_ty = llvm::Type::getInt32Ty(*ctx->Context);
  const auto i64_ty = llvm::Type::getInt64Ty(*ctx->Context);
  const auto void_ty = llvm::Type::getVoidTy(*ctx->Context);

  // Get the call target embedded in the std library via the
  // sppc ffi bindings.
  auto callee = mod->getOrInsertFunction(
    "sppc_check_failed",
    llvm::FunctionType::get(void_ty, {i32_ty, i64_ty, i64_ty}, false));

  // Assuming the function has been found, set a few llvm attrs
  // on it, for optimization.
  if (const auto fn = llvm::dyn_cast<llvm::Function>(callee.getCallee())) {
    fn->setDoesNotReturn();
    fn->setDoesNotThrow();
    fn->addFnAttr(llvm::Attribute::Cold);

    // With debug info, each failed check keeps its own call, and so its own
    // line in a crash report; merged, the call would have the line of none
    // of them. Without it there is no line to keep, and merging saves code.
    if (ctx->DiBuilder != nullptr) {
      fn->addFnAttr(llvm::Attribute::NoMerge);
    }
  }

  // Create a call to the check-failed function, passing in the
  // "a" and "b" attributes if they are present, otherwise using
  // zero as fallback defaults.
  const auto zero = llvm::ConstantInt::get(i64_ty, 0);
  ctx->Builder.CreateCall(
    callee, {
      llvm::ConstantInt::get(i32_ty, std::to_underlying(check)),
      a != nullptr ? ctx->Builder.CreateZExtOrTrunc(a, i64_ty) : zero,
      b != nullptr ? ctx->Builder.CreateZExtOrTrunc(b, i64_ty) : zero
    });
  ctx->Builder.CreateUnreachable();
}

auto spp::codegen::fn_impls::EmitFloatToIntCheck(
  LlvmCtx *const ctx, llvm::Value *value, llvm::Type const *int_ty, const bool is_signed) -> void {
  const auto uid = "." + spp::utils::Uid();
  const auto i64_ty = llvm::Type::getInt64Ty(*ctx->Context);
  const auto float_ty = value->getType();
  const auto &sem = float_ty->getFltSemantics();
  const auto width = int_ty->getIntegerBitWidth();
  const auto power = [&](const bool negative, const unsigned exp) {
    auto result = llvm::APFloat(sem);
    result.convertFromAPInt(
      llvm::APInt::getOneBitSet(width + 1, exp), false, llvm::APFloat::rmNearestTiesToEven);
    if (negative) { result.changeSign(); }
    return result;
  };
  const auto lo = is_signed ? power(true, width - 1) : llvm::APFloat::getZero(sem);
  const auto hi = power(false, is_signed ? width - 1 : width);

  // Ordered compares, so NaN fails both.
  const auto truncated = ctx->Builder.CreateUnaryIntrinsic(
    llvm::Intrinsic::trunc, value, nullptr, "conv.float.trunc" + uid);
  const auto lo_val = llvm::ConstantFP::get(float_ty, lo);
  const auto lo_ok = lo.isInfinity()
    ? ctx->Builder.CreateFCmpOGT(truncated, lo_val, "conv.float.lo_ok" + uid)
    : ctx->Builder.CreateFCmpOGE(truncated, lo_val, "conv.float.lo_ok" + uid);
  const auto hi_ok = ctx->Builder.CreateFCmpOLT(
    truncated, llvm::ConstantFP::get(float_ty, hi), "conv.float.hi_ok" + uid);

  const auto fn = ctx->Builder.GetInsertBlock()->getParent();
  const auto ok_bb = llvm::BasicBlock::Create(*ctx->Context, "conv.float.ok" + uid, fn);
  const auto bad_bb = llvm::BasicBlock::Create(*ctx->Context, "conv.float.bad" + uid, fn);
  ctx->Builder.CreateCondBr(ctx->Builder.CreateAnd(lo_ok, hi_ok, "conv.float.in_range" + uid), ok_bb, bad_bb);

  // Reported by the type it was converting to, as the crash
  // path cannot format a float.
  ctx->Builder.SetInsertPoint(bad_bb);
  EmitCheckFailed(
    ctx, RuntimeCheck::FloatToInt,
    llvm::ConstantInt::get(i64_ty, static_cast<std::uint64_t>(width)),
    llvm::ConstantInt::get(i64_ty, is_signed ? 1 : 0));
  ctx->Builder.SetInsertPoint(ok_bb);
}

/// [CHECKED]
auto spp::codegen::fn_impls::EmitCheckedShift(
  LlvmCtx *ctx, const BinOp op,
  llvm::Value *a, llvm::Value *b) -> llvm::Value* {
  const auto uid = "." + spp::utils::Uid();
  const auto ty = a->getType();
  const auto width = ty->getIntegerBitWidth();
  const auto dist_ty = llvm::cast<llvm::IntegerType>(b->getType());

  // Checked at the distance's own width: narrowing it first would wrap one past the operand's type into range
  // ("1_u8 << 256_u32" shifting by 0). A distance type too narrow to hold the width can never reach it.
  const auto dist_bits = dist_ty->getBitWidth();
  if (dist_bits >= 64 or (static_cast<std::uint64_t>(width) >> dist_bits) == 0) {
    const auto width_val = llvm::ConstantInt::get(dist_ty, width);
    const auto fn = ctx->Builder.GetInsertBlock()->getParent();
    const auto ok_bb = llvm::BasicBlock::Create(*ctx->Context, "shift.ok" + uid, fn);
    const auto fail_bb = llvm::BasicBlock::Create(*ctx->Context, "shift.fail" + uid, fn);
    ctx->Builder.CreateCondBr(
      ctx->Builder.CreateICmpUGE(b, width_val, "shift.wide" + uid), fail_bb, ok_bb);
    ctx->Builder.SetInsertPoint(fail_bb);
    EmitCheckFailed(ctx, RuntimeCheck::ShiftDistance, b, width_val);
    ctx->Builder.SetInsertPoint(ok_bb);
  }

  const auto by = ctx->Builder.CreateZExtOrTrunc(b, ty, "shift.by" + uid);
  return op == BinOp::Shl ? ctx->Builder.CreateShl(a, by, "shift.result" + uid)
    : op == BinOp::LShr ? ctx->Builder.CreateLShr(a, by, "shift.result" + uid)
    : ctx->Builder.CreateAShr(a, by, "shift.result" + uid);
}

auto spp::codegen::fn_impls::EmitSaturatingShift(
  LlvmCtx *ctx, const bool is_signed, llvm::Value *a, llvm::Value *b) -> llvm::Value* {
  const auto uid = "." + spp::utils::Uid();
  const auto ty = llvm::cast<llvm::IntegerType>(a->getType());
  const auto zero = llvm::ConstantInt::get(ty, 0);
  const auto too_wide = ctx->Builder.CreateICmpUGE(
    b, llvm::ConstantInt::get(ty, ty->getBitWidth()), "shift.wide" + uid);
  const auto safe = ctx->Builder.CreateSelect(too_wide, zero, b, "shift.safe" + uid);
  const auto intrinsic_fn = llvm::Intrinsic::getOrInsertDeclaration(
    ctx->Module.get(), is_signed ? llvm::Intrinsic::sshl_sat : llvm::Intrinsic::ushl_sat, {ty});
  const auto raw = ctx->Builder.CreateCall(intrinsic_fn, {a, safe}, "shift.raw" + uid);

  // Past the width: the type's bound on the value's side.
  const auto max = is_signed
    ? llvm::APInt::getSignedMaxValue(ty->getBitWidth())
    : llvm::APInt::getMaxValue(ty->getBitWidth());
  auto bound = llvm::cast<llvm::Value>(llvm::ConstantInt::get(ty, max));
  if (is_signed) {
    const auto min = llvm::ConstantInt::get(ty, llvm::APInt::getSignedMinValue(ty->getBitWidth()));
    bound = ctx->Builder.CreateSelect(
      ctx->Builder.CreateICmpSLT(a, zero, "shift.negative" + uid), min, bound, "shift.bound" + uid);
  }
  bound = ctx->Builder.CreateSelect(
    ctx->Builder.CreateICmpEQ(a, zero, "shift.zero" + uid), zero, bound, "shift.bound" + uid);
  return ctx->Builder.CreateSelect(too_wide, bound, raw, "shift.result" + uid);
}

/// [CHECKED]
auto spp::codegen::fn_impls::EmitOverflowPair(
  LlvmCtx *ctx, const BinOp op,
  llvm::Value *a, llvm::Value *b)
  -> spp::Pair<llvm::Value*, llvm::Value*> {
  const auto uid = "." + spp::utils::Uid();

  // Get the intrinsic based off the selected operation from
  // the calling function.
  auto intrinsic = llvm::Intrinsic::sadd_with_overflow;
  switch (op) {
    case BinOp::SAddChecked: intrinsic = llvm::Intrinsic::sadd_with_overflow;
      break;
    case BinOp::UAddChecked: intrinsic = llvm::Intrinsic::uadd_with_overflow;
      break;
    case BinOp::SSubChecked: intrinsic = llvm::Intrinsic::ssub_with_overflow;
      break;
    case BinOp::USubChecked: intrinsic = llvm::Intrinsic::usub_with_overflow;
      break;
    case BinOp::SMulChecked: intrinsic = llvm::Intrinsic::smul_with_overflow;
      break;
    case BinOp::UMulChecked: intrinsic = llvm::Intrinsic::umul_with_overflow;
      break;
    default: spp::Ice(std::format("not a checked arithmetic BinOp: {}", static_cast<int>(op)));
  }

  // Create a call ingo the intrinsic with the detected
  // types. Because of the S++ type system, the left and
  // right operands will be the same type.
  const auto pair = ctx->Builder.CreateCall(
    llvm::Intrinsic::getOrInsertDeclaration(ctx->Module.get(), intrinsic, {a->getType()}),
    {a, b}, "arith.checked" + uid);

  // Return a pair of function calls to get the value
  // and if there is an overflow or not.
  return {
    ctx->Builder.CreateExtractValue(pair, 0, "arith.value" + uid),
    ctx->Builder.CreateExtractValue(pair, 1, "arith.overflowed" + uid)
  };
}

/// [CHECKED]
auto spp::codegen::fn_impls::EmitCheckedArith(
  LlvmCtx *ctx, const BinOp op,
  llvm::Value *a, llvm::Value *b) -> llvm::Value* {
  const auto uid = "." + spp::utils::Uid();

  // One check per operation, so the report names the check
  // that failed rather than just "arithmetic". Distinct
  // checks cost one extra landing block per operation kind
  // per function, which is why they are per operation and
  // not per operation *site*.
  auto check = RuntimeCheck{};
  switch (op) {
    case BinOp::SAddChecked:
      check = RuntimeCheck::SignedAdd;
      break;
    case BinOp::UAddChecked:
      check = RuntimeCheck::UnsignedAdd;
      break;
    case BinOp::SSubChecked:
      check = RuntimeCheck::SignedSub;
      break;
    case BinOp::USubChecked:
      check = RuntimeCheck::UnsignedSub;
      break;
    case BinOp::SMulChecked:
      check = RuntimeCheck::SignedMul;
      break;
    case BinOp::UMulChecked:
      check = RuntimeCheck::UnsignedMul;
      break;
    default:
      spp::Ice(std::format("not a checked arithmetic BinOp: {}", static_cast<int>(op)));
  }

  // Call the low level overflow-safe arithmetic implementation
  // function, and destructure the results. The "overflowed"
  // flag will be used to branch.
  const auto fn = ctx->Builder.GetInsertBlock()->getParent();
  const auto overflowed = EmitOverflowPair(ctx, op, a, b).second;

  // The result, as the plain operation flagged as not wrapping
  // ("nuw" or "nsw"), rather than the intrinsic's value: on the
  // path that uses it there was no overflow, so the flag holds,
  // and it is what LLVM's analyses read. The intrinsic's value is
  // opaque to them, so "(lo + 16) - lo" did not fold to 16, a
  // loop bound built with checked arithmetic had no trip count,
  // and checks it already proves (that subtraction cannot
  // underflow) stayed. The flagged op is poison if it wraps, but
  // it is only used past the check. Only the intrinsic's bit is
  // used, which the backend fuses back with the op ("add", "jo").
  const auto flagged = [&]() -> llvm::Value* {
    const auto name = "arith.result" + uid;
    switch (op) {
      case BinOp::SAddChecked: return ctx->Builder.CreateAdd(a, b, name, false, true);
      case BinOp::UAddChecked: return ctx->Builder.CreateAdd(a, b, name, true, false);
      case BinOp::SSubChecked: return ctx->Builder.CreateSub(a, b, name, false, true);
      case BinOp::USubChecked: return ctx->Builder.CreateSub(a, b, name, true, false);
      case BinOp::SMulChecked: return ctx->Builder.CreateMul(a, b, name, false, true);
      default: return ctx->Builder.CreateMul(a, b, name, true, false);
    }
  }();

  // Define the pass and fail states of an arithmetic operation,
  // and branch based on the "overflowed" flag.
  const auto ok_bb = llvm::BasicBlock::Create(
    *ctx->Context, "arith.ok" + uid, fn);
  const auto fail_bb = llvm::BasicBlock::Create(
    *ctx->Context, "arith.fail" + uid, fn);
  ctx->Builder.CreateCondBr(overflowed, fail_bb, ok_bb);

  // No branch weights: the call is "cold noreturn" and the block
  // ends in "unreachable", which is already everything block
  // placement needs to sink it.
  ctx->Builder.SetInsertPoint(fail_bb);
  EmitCheckFailed(ctx, check);
  ctx->Builder.SetInsertPoint(ok_bb);
  return flagged;
}

auto spp::codegen::fn_impls::FloatChecksOn() -> bool {
  return utils::features::IsEnabled(utils::features::ConfigKey::BinaryCodegenFloatChecks);
}

auto spp::codegen::fn_impls::EmitFloatNotFinite(LlvmCtx *ctx, llvm::Value *result) -> llvm::Value* {
  // A "uno" compare, one instruction on SSE2 (whose others are "eq", "lt", "le" and their negations: "one" and "ueq"
  // are two there, and "|x| == inf" an integer compare of 64-bit lanes, which SSE2 lacks), of "r - r", a NaN exactly
  // when "r" is not finite (InstCombine turns "|r| uge inf" into "ueq"), and not folded without "nnan".
  const auto uid = "." + spp::utils::Uid();
  return ctx->Builder.CreateFCmpUNO(
    ctx->Builder.CreateFSub(result, result, "float.self_diff" + uid), llvm::ConstantFP::getZero(result->getType()),
    "float.not_finite" + uid);
}

auto spp::codegen::fn_impls::EmitFloatCheck(
  LlvmCtx *ctx, const FloatOp op, const llvm::function_ref<llvm::Value*()> by_zero, llvm::Value *result) -> void {
  const auto uid = "." + spp::utils::Uid();
  const auto fn = ctx->Builder.GetInsertBlock()->getParent();
  const auto i64_ty = llvm::Type::getInt64Ty(*ctx->Context);
  const auto what = llvm::ConstantInt::get(i64_ty, std::to_underlying(op));
  const auto width = llvm::ConstantInt::get(i64_ty, result->getType()->getPrimitiveSizeInBits().getFixedValue());

  // One hot test, "not finite ? classify : ok", which the AIR pass defers as it does an overflow check (reporting a
  // deferred one as "FloatNotFinite": the classifier reads the result, which is gone by the loop's exit). The cold
  // classifier only runs on the way to an abort, so the kind costs nothing on the hot path: a NaN is invalid, an
  // infinity a division by zero where "by_zero" holds, else an overflow.
  const auto ok_bb = llvm::BasicBlock::Create(*ctx->Context, "float.ok" + uid, fn);
  const auto classify_bb = llvm::BasicBlock::Create(*ctx->Context, "float.classify" + uid, fn);
  ctx->Builder.CreateCondBr(EmitFloatNotFinite(ctx, result), classify_bb, ok_bb);
  const auto fail_bb = [&](const RuntimeCheck check) {
    const auto abort_bb = llvm::BasicBlock::Create(*ctx->Context, "float.fail" + uid, fn);
    ctx->Builder.SetInsertPoint(abort_bb);
    EmitCheckFailed(ctx, check, what, width);
    return abort_bb;
  };

  const auto invalid_bb = fail_bb(RuntimeCheck::FloatInvalid);
  const auto overflow_bb = fail_bb(RuntimeCheck::FloatOverflow);
  const auto infinite_bb = by_zero
    ? llvm::BasicBlock::Create(*ctx->Context, "float.infinite" + uid, fn)
    : overflow_bb;
  ctx->Builder.SetInsertPoint(classify_bb);
  ctx->Builder.CreateCondBr(
    ctx->Builder.CreateFCmpUNO(result, result, "float.invalid" + uid), invalid_bb, infinite_bb);
  if (by_zero) {
    ctx->Builder.SetInsertPoint(infinite_bb);
    const auto zero_bb = fail_bb(RuntimeCheck::FloatDivideByZero);
    ctx->Builder.SetInsertPoint(infinite_bb);
    ctx->Builder.CreateCondBr(by_zero(), zero_bb, overflow_bb);
  }
  ctx->Builder.SetInsertPoint(ok_bb);
}

auto spp::codegen::fn_impls::EmitCheckedFloatArith(
  LlvmCtx *ctx, const BinOp op,
  llvm::Value *a, llvm::Value *b) -> llvm::Value* {
  const auto [plain, what] = [op]() -> Pair<BinOp, FloatOp> {
    switch (op) {
      case BinOp::FAddChecked: return {BinOp::FAdd, FloatOp::Add};
      case BinOp::FSubChecked: return {BinOp::FSub, FloatOp::Sub};
      case BinOp::FMulChecked: return {BinOp::FMul, FloatOp::Mul};
      case BinOp::FDivChecked: return {BinOp::FDiv, FloatOp::Div};
      case BinOp::FRemChecked: return {BinOp::FRem, FloatOp::Rem};
      default: spp::Ice(std::format("not a checked float BinOp: {}", static_cast<int>(op)));
    }
  }();
  const auto result = ApplyBinOp(ctx, plain, a, b);
  if (FloatChecksOn()) {
    const auto zero_divisor = [&]() -> llvm::Value* {
      return ctx->Builder.CreateFCmpOEQ(b, llvm::ConstantFP::getZero(b->getType()), "float.zero_divisor");
    };
    EmitFloatCheck(ctx, what, op == BinOp::FDivChecked ? zero_divisor : llvm::function_ref<llvm::Value*()>(), result);
  }
  return result;
}

auto spp::codegen::fn_impls::ConversionCanOverflow(
  const ConvOp op, llvm::Type const *src_ty, llvm::Type const *dest_ty) -> bool {
  if (not dest_ty->isFloatingPointTy()) { return false; }
  const auto max_exponent = llvm::APFloat::semanticsMaxExponent(dest_ty->getFltSemantics());
  switch (op) {
    case ConvOp::FPTrunc: return true;
    case ConvOp::UIToFP: return static_cast<int>(src_ty->getIntegerBitWidth()) > max_exponent;
    case ConvOp::SIToFP: return static_cast<int>(src_ty->getIntegerBitWidth()) - 1 > max_exponent;
    default: return false;
  }
}

auto spp::codegen::fn_impls::EmitCheckedDivRem(
  LlvmCtx *ctx, const BinOp op,
  llvm::Value *a, llvm::Value *b) -> llvm::Value* {
  const auto uid = "." + spp::utils::Uid();
  const auto ty = a->getType();
  const auto fn = ctx->Builder.GetInsertBlock()->getParent();
  const auto neg_one = llvm::ConstantInt::getSigned(ty, -1);

  // Branch to a failed check when "failed" is set, and carry
  // on in a fresh block otherwise.
  const auto fail_if = [&](llvm::Value *failed, const RuntimeCheck check) {
    const auto ok_bb = llvm::BasicBlock::Create(*ctx->Context, "divrem.ok" + uid, fn);
    const auto fail_bb = llvm::BasicBlock::Create(*ctx->Context, "divrem.fail" + uid, fn);
    ctx->Builder.CreateCondBr(failed, fail_bb, ok_bb);
    ctx->Builder.SetInsertPoint(fail_bb);
    EmitCheckFailed(ctx, check);
    ctx->Builder.SetInsertPoint(ok_bb);
  };

  const auto is_div = op == BinOp::SDiv or op == BinOp::UDiv;
  fail_if(
    ctx->Builder.CreateICmpEQ(b, llvm::ConstantInt::get(ty, 0), "divrem.by_zero" + uid),
    is_div ? RuntimeCheck::DivideByZero : RuntimeCheck::RemainderByZero);

  switch (op) {
    case BinOp::UDiv: return ctx->Builder.CreateUDiv(a, b, "divrem.result" + uid);
    case BinOp::URem: return ctx->Builder.CreateURem(a, b, "divrem.result" + uid);
    case BinOp::SDiv: {
      const auto min = llvm::ConstantInt::get(ty, llvm::APInt::getSignedMinValue(ty->getIntegerBitWidth()));
      const auto overflows = ctx->Builder.CreateAnd(
        ctx->Builder.CreateICmpEQ(a, min, "divrem.is_min" + uid),
        ctx->Builder.CreateICmpEQ(b, neg_one, "divrem.by_neg_one" + uid),
        "divrem.overflows" + uid);
      fail_if(overflows, RuntimeCheck::SignedDiv);
      return ctx->Builder.CreateSDiv(a, b, "divrem.result" + uid);
    }
    case BinOp::SRem: {
      const auto by_neg_one = ctx->Builder.CreateICmpEQ(b, neg_one, "divrem.by_neg_one" + uid);
      const auto divisor = ctx->Builder.CreateSelect(
        by_neg_one, llvm::ConstantInt::get(ty, 1), b, "divrem.divisor" + uid);
      return ctx->Builder.CreateSRem(a, divisor, "divrem.result" + uid);
    }
    default:
      spp::Ice(std::format("not a division BinOp: {}", static_cast<int>(op)));
  }
}

auto spp::codegen::fn_impls::F8Format(LlvmCtx *ctx) -> llvm::Value* {
  return llvm::MetadataAsValue::get(*ctx->Context, llvm::MDString::get(*ctx->Context, "Float8E4M3FN"));
}

auto spp::codegen::fn_impls::EmitF8Decode(
  LlvmCtx *ctx, llvm::Value *bits, llvm::Type *dest_ty) -> llvm::Value* {
  const auto f32_ty = ctx->Builder.getFloatTy();
  const auto decode = llvm::Intrinsic::getOrInsertDeclaration(
    ctx->Module.get(), llvm::Intrinsic::convert_from_arbitrary_fp, {f32_ty, bits->getType()});
  const auto value = ctx->Builder.CreateCall(decode, {bits, F8Format(ctx)});
  return ctx->Builder.CreateFPCast(value, dest_ty);
}

auto spp::codegen::fn_impls::EmitF8Encode(
  LlvmCtx *ctx, llvm::Value *value) -> llvm::Value* {
  auto &builder = ctx->Builder;
  const auto f32_ty = builder.getFloatTy();
  const auto src_ty = value->getType();
  auto narrowed = value;
  if (src_ty->getPrimitiveSizeInBits() < 32) {
    narrowed = builder.CreateFPExt(value, f32_ty);
  }
  else if (src_ty->getPrimitiveSizeInBits() > 32) {
    const auto nearest = builder.CreateFPTrunc(value, f32_ty);
    const auto back = builder.CreateFPExt(nearest, src_ty);
    const auto away = builder.CreateFCmpOGT(
      builder.CreateUnaryIntrinsic(llvm::Intrinsic::fabs, back),
      builder.CreateUnaryIntrinsic(llvm::Intrinsic::fabs, value));
    const auto bits = builder.CreateBitCast(nearest, builder.getInt32Ty());
    const auto toward_zero = builder.CreateSelect(away, builder.CreateSub(bits, builder.getInt32(1)), bits);
    const auto odd = builder.CreateSelect(
      builder.CreateFCmpUNE(back, value), builder.CreateOr(toward_zero, builder.getInt32(1)), toward_zero);
    narrowed = builder.CreateBitCast(odd, f32_ty);
  }
  const auto encode = llvm::Intrinsic::getOrInsertDeclaration(
    ctx->Module.get(), llvm::Intrinsic::convert_to_arbitrary_fp, {builder.getInt8Ty(), f32_ty});
  const auto to_nearest = llvm::MDString::get(*ctx->Context, "round.tonearest");
  const auto rounding = llvm::MetadataAsValue::get(*ctx->Context, to_nearest);
  return builder.CreateCall(encode, {narrowed, F8Format(ctx), rounding, builder.getTrue()});
}

auto spp::codegen::fn_impls::ConvOpIsDefined(
  const ConvOp op,
  llvm::Type const *src,
  llvm::Type const *dst)
  -> bool {
  using ConvOp = ConvOp;
  const auto ints = src->isIntegerTy() and dst->isIntegerTy();

  // A float's width; an "F8" is its bits, an "i8", which only a
  // float conversion can be given, so it is one here.
  const auto float_bits = [](llvm::Type const *ty) -> unsigned {
    if (ty->isFloatingPointTy()) { return static_cast<unsigned>(ty->getPrimitiveSizeInBits()); }
    return ty->isIntegerTy(8) ? 8u : 0u;
  };
  switch (op) {
    case ConvOp::Trunc: return ints and src->getIntegerBitWidth() > dst->getIntegerBitWidth();
    case ConvOp::SExt:
    case ConvOp::ZExt: return ints and src->getIntegerBitWidth() < dst->getIntegerBitWidth();
    case ConvOp::FPTrunc: return float_bits(dst) != 0 and float_bits(src) > float_bits(dst);
    case ConvOp::FPTruncIeee: return dst->isFloatingPointTy() and float_bits(src) > float_bits(dst);
    case ConvOp::FPExt: return float_bits(src) != 0 and float_bits(src) < float_bits(dst);
    case ConvOp::SIToFP:
    case ConvOp::UIToFP: return src->isIntegerTy() and dst->isFloatingPointTy();
    case ConvOp::FPToSI:
    case ConvOp::FPToUI: return src->isFloatingPointTy() and dst->isIntegerTy();
    // A struct or an array has no primitive size (0 for every one), so two of them would read as the same size, and
    // llvm rejects a bitcast of either; "bit_cast" is bounded to scalars in std, this keeps any other caller off it.
    case ConvOp::BitCast: return not src->isAggregateType() and not dst->isAggregateType()
        and src->isPtrOrPtrVectorTy() == dst->isPtrOrPtrVectorTy()
        and (src->isPtrOrPtrVectorTy() or src->getPrimitiveSizeInBits() == dst->getPrimitiveSizeInBits());
    default: spp::Ice(std::format("unhandled ConvOp: {}", static_cast<int>(op)));
  }
}

auto spp::codegen::fn_impls::MemOpsAddress(
  spp::analyse::scopes::ScopeManager *sm,
  spp::asts::FunctionParameterAst const &param,
  llvm::Value *at,
  spp::codegen::LlvmCtx *ctx,
  const spp::StrView name,
  llvm::Type *elem_ty)
  -> llvm::Value* {
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto sym = sm->CurrentScope->FindVarSymbol(param.ExtractName().get());
  const auto borrow = ctx->Builder.CreateLoad(ptr_ty, sym->LlvmInfo->Alloca, spp::Str(name) + ".borrow");
  const auto base = ctx->Builder.CreateLoad(ptr_ty, borrow, spp::Str(name) + ".base");
  if (elem_ty == nullptr) { elem_ty = llvm::Type::getInt8Ty(*ctx->Context); }
  // Deliberately not "inbounds", unlike the indexing GEPs: a prefetch may name
  // an address past the end of what it is given.
  return ctx->Builder.CreateGEP(elem_ty, base, at, spp::Str(name));
}

auto spp::codegen::fn_impls::MemOpsValue(
  spp::analyse::scopes::ScopeManager *sm,
  spp::asts::FunctionParameterAst const &param,
  llvm::Type *ty,
  spp::codegen::LlvmCtx *ctx,
  const spp::StrView name)
  -> llvm::Value* {
  const auto sym = sm->CurrentScope->FindVarSymbol(param.ExtractName().get());
  return ctx->Builder.CreateLoad(ty, sym->LlvmInfo->Alloca, name);
}

auto spp::codegen::fn_impls::CompParamU64(
  spp::analyse::scopes::ScopeManager const *sm,
  spp::Str const &name)
  -> std::uint64_t {
  const auto param_name = IdentifierAst(0uz, name);
  const auto sym = sm->CurrentScope->FindVarSymbol(&param_name);
  SPP_ASSERT(sym != nullptr);

  // A template never reaches code generation, so the parameter is always bound to a value by the time this runs: read
  // it off the binding's identity.
  const auto value = U64Of(sm->CurrentScope->CompIdOfSymbol(*sym));
  SPP_ASSERT(value.has_value());
  return *value;
}

// =========================================================================================================
// Layer 1: function + entry-block creation.
// =========================================================================================================

auto spp::codegen::fn_impls::SimpleCreateFn(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ret_ty, Vec<llvm::Type*> const &param_tys)
  -> llvm::Function* {
  if (const auto declared = proto->GetLlvmFn(); declared != nullptr and declared->Target != nullptr) {
    return declared->Target;
  }

  const auto uid = "." + utils::Uid();
  const auto name = mangle::MangleFnName(*sm->CurrentScope, *proto);
  const auto fn_ty = llvm::FunctionType::get(ret_ty, param_tys, false);
  const auto fn = llvm::Function::Create(fn_ty, llvm::Function::ExternalLinkage, name, ctx->Module.get());
  const auto entry_bb = llvm::BasicBlock::Create(*ctx->Context, "entry" + uid, fn);
  ctx->Builder.SetInsertPoint(entry_bb);
  return fn;
}

// =========================================================================================================
// Layer 2: enum-driven operation dispatchers.
// =========================================================================================================

auto spp::codegen::fn_impls::IsCompareBinOp(
  const BinOp op) -> bool {
  switch (op) {
    case BinOp::ICmpEQ:
    case BinOp::ICmpNE:
    case BinOp::ICmpSLT:
    case BinOp::ICmpULT:
    case BinOp::ICmpSLE:
    case BinOp::ICmpULE:
    case BinOp::ICmpSGT:
    case BinOp::ICmpUGT:
    case BinOp::ICmpSGE:
    case BinOp::ICmpUGE:
    case BinOp::FCmpOEQ:
    case BinOp::FCmpUNE:
    case BinOp::FCmpOLT:
    case BinOp::FCmpOLE:
    case BinOp::FCmpOGT:
    case BinOp::FCmpOGE:
      return true;
    default:
      return false;
  }
}

auto spp::codegen::fn_impls::ApplyBinOp(
  LlvmCtx *ctx, const BinOp op, llvm::Value *a, llvm::Value *b)
  -> llvm::Value* {
  const auto name = "result" + utils::Uid();
  switch (op) {
    case BinOp::Add: return ctx->Builder.CreateAdd(a, b, name);
    case BinOp::Sub: return ctx->Builder.CreateSub(a, b, name);
    case BinOp::Mul: return ctx->Builder.CreateMul(a, b, name);
    case BinOp::SDiv:
    case BinOp::UDiv:
    case BinOp::SRem:
    case BinOp::URem: return EmitCheckedDivRem(ctx, op, a, b);
    case BinOp::Shl:
    case BinOp::LShr:
    case BinOp::AShr: return EmitCheckedShift(ctx, op, a, b);
    case BinOp::Or: return ctx->Builder.CreateOr(a, b, name);
    case BinOp::And: return ctx->Builder.CreateAnd(a, b, name);
    case BinOp::Xor: return ctx->Builder.CreateXor(a, b, name);
    case BinOp::ICmpEQ: return ctx->Builder.CreateICmpEQ(a, b, name);
    case BinOp::ICmpNE: return ctx->Builder.CreateICmpNE(a, b, name);
    case BinOp::ICmpSLT: return ctx->Builder.CreateICmpSLT(a, b, name);
    case BinOp::ICmpULT: return ctx->Builder.CreateICmpULT(a, b, name);
    case BinOp::ICmpSLE: return ctx->Builder.CreateICmpSLE(a, b, name);
    case BinOp::ICmpULE: return ctx->Builder.CreateICmpULE(a, b, name);
    case BinOp::ICmpSGT: return ctx->Builder.CreateICmpSGT(a, b, name);
    case BinOp::ICmpUGT: return ctx->Builder.CreateICmpUGT(a, b, name);
    case BinOp::ICmpSGE: return ctx->Builder.CreateICmpSGE(a, b, name);
    case BinOp::ICmpUGE: return ctx->Builder.CreateICmpUGE(a, b, name);
    case BinOp::FCmpOEQ: return ctx->Builder.CreateFCmpOEQ(a, b, name);
    case BinOp::FCmpUNE: return ctx->Builder.CreateFCmpUNE(a, b, name);
    case BinOp::FCmpOLT: return ctx->Builder.CreateFCmpOLT(a, b, name);
    case BinOp::FCmpOLE: return ctx->Builder.CreateFCmpOLE(a, b, name);
    case BinOp::FCmpOGT: return ctx->Builder.CreateFCmpOGT(a, b, name);
    case BinOp::FCmpOGE: return ctx->Builder.CreateFCmpOGE(a, b, name);
    case BinOp::FAdd: return ctx->Builder.CreateFAdd(a, b, name);
    case BinOp::FSub: return ctx->Builder.CreateFSub(a, b, name);
    case BinOp::FMul: return ctx->Builder.CreateFMul(a, b, name);
    case BinOp::FDiv: return ctx->Builder.CreateFDiv(a, b, name);
    case BinOp::FRem: return ctx->Builder.CreateFRem(a, b, name);
    case BinOp::SAddChecked:
    case BinOp::UAddChecked:
    case BinOp::SSubChecked:
    case BinOp::USubChecked:
    case BinOp::SMulChecked:
    case BinOp::UMulChecked: return EmitCheckedArith(ctx, op, a, b);
    case BinOp::FAddChecked:
    case BinOp::FSubChecked:
    case BinOp::FMulChecked:
    case BinOp::FDivChecked:
    case BinOp::FRemChecked: return EmitCheckedFloatArith(ctx, op, a, b);
    default: Ice(std::format("Unsupported BinOp type: {}", name));
  }
}

auto spp::codegen::fn_impls::ApplyUnOp(
  LlvmCtx *ctx, const UnOp op, llvm::Value *a) -> llvm::Value* {
  const auto name = "result" + utils::Uid();
  switch (op) {
    // Checked as every signed arithmetic is: "0 - MIN" overflows ("sneg"; std's
    // "neg_wrapping" and friends handle MIN themselves).
    case UnOp::Neg: return EmitCheckedArith(ctx, BinOp::SSubChecked, llvm::ConstantInt::get(a->getType(), 0), a);
    case UnOp::Not: return ctx->Builder.CreateNot(a, name);
    case UnOp::FNeg: return ctx->Builder.CreateFNeg(a, name);
    case UnOp::FSqrt: return ctx->Builder.CreateUnaryIntrinsic(llvm::Intrinsic::sqrt, a, nullptr, name);
    case UnOp::FSqrtChecked: {
      const auto result = ctx->Builder.CreateUnaryIntrinsic(llvm::Intrinsic::sqrt, a, nullptr, name);
      if (FloatChecksOn()) { EmitFloatCheck(ctx, FloatOp::Sqrt, {}, result); }
      return result;
    }
    default: Ice(std::format("Unsupported UnOp type: {}", name));
  }
}

auto spp::codegen::fn_impls::ApplyConvOp(
  LlvmCtx *ctx, const ConvOp op, llvm::Value *a, llvm::Type *dest_ty) -> llvm::Value* {
  const auto name = "result" + utils::Uid();
  switch (op) {
    case ConvOp::SIToFP: return ctx->Builder.CreateSIToFP(a, dest_ty, name);
    case ConvOp::UIToFP: return ctx->Builder.CreateUIToFP(a, dest_ty, name);
    case ConvOp::FPTrunc:
      return dest_ty->isIntegerTy() ? EmitF8Encode(ctx, a) : ctx->Builder.CreateFPTrunc(a, dest_ty, name);
    case ConvOp::FPTruncIeee: return ctx->Builder.CreateFPTrunc(a, dest_ty, name);
    case ConvOp::Trunc: return ctx->Builder.CreateTrunc(a, dest_ty, name);
    case ConvOp::SExt: return ctx->Builder.CreateSExt(a, dest_ty, name);
    case ConvOp::ZExt: return ctx->Builder.CreateZExt(a, dest_ty, name);
    case ConvOp::FPExt:
      return a->getType()->isIntegerTy() ? EmitF8Decode(ctx, a, dest_ty) : ctx->Builder.CreateFPExt(a, dest_ty, name);
    case ConvOp::BitCast: return ctx->Builder.CreateBitCast(a, dest_ty, name);
    case ConvOp::FPToSI: return ctx->Builder.CreateFPToSI(a, dest_ty, name);
    case ConvOp::FPToUI: return ctx->Builder.CreateFPToUI(a, dest_ty, name);
    default: Ice(std::format("Unsupported ConvOp type: {}", name));
  }
}

auto spp::codegen::fn_impls::SimpleIntrinsicBinop(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const BinOp op) -> void {
  // "ty" (per the dispatcher) is always the function's declared RETURN type. For arithmetic ops that's also the
  // operand type ("T, T -> T"). For comparisons the return type is "Bool" (i1), so the *operand* type has to be read
  // off the function's own first parameter instead - "ty" alone can't give us both.
  const auto param0_name = proto->FnParamGroup->GetAllParams()[0]->ExtractName().get();
  const auto param0_type = sm->CurrentScope->FindVarSymbol(param0_name)->Type.get();
  const auto operand_ty = IsCompareBinOp(op)
    ? GetLlvmTypeOf(TypeRef::Of(*param0_type, *sm->CurrentScope).WithoutConvention(), ctx)
    : ty;

  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{operand_ty, operand_ty});

  // A borrowed operand arrives as the address of the value rather than the value. Every comparison takes its two the
  // that way ("eq(this: &T, that: &T)"), where the arithmetic ones take theirs by value ("add(this: T, that: T)"), so
  // an operand is only usable as it arrives when its own parameter says it is - applying the operation to the two
  // addresses instead asks where the operands live rather than what they are, and for two distinct temporaries that
  // folds to a constant.
  const auto params = proto->FnParamGroup->GetAllParams();
  const auto operand_of = [&](llvm::Value *arg, FunctionParameterAst const &param) {
    if (param.Type->GetConvention() == nullptr) { return arg; }
    const auto value_ty = GetLlvmTypeOf(
      TypeRef::Of(*param.Type, *sm->CurrentScope).WithoutConvention(), ctx);
    return llvm::cast<llvm::Value>(ctx->Builder.CreateLoad(value_ty, arg, "intrinsic.operand"));
  };

  const auto lhs = operand_of(fn->arg_begin(), *params[0]);
  const auto rhs = operand_of(fn->arg_begin() + 1, *params[1]);

  // A shift is the one binary operation whose two operands are separately typed in the source ("bit_shl[T, U](this: T,
  // by: U)"), because a shift distance is a count rather than a value of the thing being shifted. It is passed as it
  // is: "EmitCheckedShift" checks it at its own width before narrowing it to the shifted value's type.
  ctx->Builder.CreateRet(ApplyBinOp(ctx, op, lhs, rhs));
}

auto spp::codegen::fn_impls::SimpleIntrinsicBinopAssign(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *, const BinOp op) -> void {
  // "(this: &mut T, that: U) -> Void": "ty" (per the dispatcher) is the declared return type "Void", not "T", so both
  // operand types are read off the parameters. The two are the same type for every operation but a shift, whose
  // distance is separately typed ("bit_shr_assign(&mut self, that: U32)") - so the slot being updated is sized from
  // "this" rather than from "that", or a "&mut U64" would be loaded and stored 32 bits at a time.
  const auto uid = "." + utils::Uid();
  const auto params = proto->FnParamGroup->GetAllParams();
  const auto value_ty = GetLlvmTypeOf(
    TypeRef::Of(*params[0]->Type, *sm->CurrentScope).WithoutConvention(), ctx);
  const auto operand_ty = GetLlvmTypeOf(
    TypeRef::Of(*params.back()->Type, *sm->CurrentScope).WithoutConvention(), ctx);

  const auto void_ty = llvm::Type::getVoidTy(*ctx->Context);
  const auto ptr_ty = llvm::cast<llvm::Type>(llvm::PointerType::get(*ctx->Context, 0));
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, void_ty, Vec{ptr_ty, operand_ty});

  const auto lhs = fn->arg_begin();
  const auto rhs = llvm::cast<llvm::Value>(fn->arg_begin() + 1);
  const auto loaded_val = ctx->Builder.CreateLoad(value_ty, lhs, "intrinsic.assign.loaded" + uid);

  // As in the by-value form, a shift distance is passed at its own type, for "EmitCheckedShift" to check and narrow.
  const auto result = ApplyBinOp(ctx, op, loaded_val, rhs);
  ctx->Builder.CreateStore(result, lhs);
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::SimpleIntrinsicUnop(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const UnOp op) -> void {
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{ty});
  const auto operand = fn->arg_begin();
  ctx->Builder.CreateRet(ApplyUnOp(ctx, op, operand));
}

auto spp::codegen::fn_impls::SimpleIntrinsicUnopAssign(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *, const UnOp op)
  -> void {
  // "(this: &mut T) -> Void": "ty" (per the dispatcher) is the declared return type "Void", not "T" - the operand
  // type is read off "this" instead. "this" is itself a "&mut T" reference, but (matching how every other
  // reference-typed symbol in this file - e.g. "self" - is resolved) "WithoutConvention" before GetLlvmTypeOf unwraps the
  // reference down to plain "T", not a raw pointer type.
  const auto uid = "." + utils::Uid();
  const auto this_param = proto->FnParamGroup->GetAllParams()[0];
  const auto operand_ty = GetLlvmTypeOf(
    TypeRef::Of(*this_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);

  const auto void_ty = llvm::Type::getVoidTy(*ctx->Context);
  const auto ptr_ty = llvm::cast<llvm::Type>(llvm::PointerType::get(*ctx->Context, 0));
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, void_ty, Vec{ptr_ty});

  const auto lhs = fn->arg_begin();
  const auto loaded_val = ctx->Builder.CreateLoad(operand_ty, lhs, "intrinsic.assign.loaded" + uid);
  const auto result = ApplyUnOp(ctx, op, loaded_val);
  ctx->Builder.CreateStore(result, lhs);
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::SimpleIntrinsicConv(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const ConvOp op) -> void {
  // "ty" (per the dispatcher) is the function's declared RETURN type - the conversion's destination. The source
  // (operand) type is read off the function's own single parameter instead, since conversions genuinely go from one
  // type to a different one (e.g. "S32 -> F64"), unlike every other builder here where operand type == return type.
  const auto param = proto->FnParamGroup->GetAllParams()[0];
  const auto param_sym = sm->CurrentScope->FindVarSymbol(param->ExtractName().get());
  const auto src_ty = GetLlvmTypeOf(param_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention(), ctx);
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{src_ty});
  const auto operand = fn->arg_begin();

  // A conversion is only defined for some source/destination pairs - a truncation has to narrow, an extension has to
  // widen, a bit cast has to keep the size. An instantiation for a pair outside that is one nothing can call: the
  // conversions are selected by a "case w of { < that_w { utrunc } > that_w { uzext } else { bit_cast } }", and every
  // arm of that gets instantiated for the widths the enclosing instantiation binds, while only the arm the widths
  // choose can ever run. The other arms are given a body that says so, rather than an instruction llvm rejects.
  if (not ConvOpIsDefined(op, src_ty, ty)) {
    EmitCheckFailed(ctx, RuntimeCheck::Conversion);
    return;
  }
  if (op == ConvOp::FPToSI or op == ConvOp::FPToUI) {
    EmitFloatToIntCheck(ctx, operand, ty, op == ConvOp::FPToSI);
  }
  const auto result = ApplyConvOp(ctx, op, operand, ty);
  if (FloatChecksOn() and ConversionCanOverflow(op, src_ty, ty)) { EmitFloatCheck(ctx, FloatOp::Convert, {}, result); }
  ctx->Builder.CreateRet(result);
}

auto spp::codegen::fn_impls::SimpleIntrinsicIsConst(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const bool is_float, const double value) -> void {
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto operand_ty = GetLlvmTypeOf(
    self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention(), ctx);
  const auto ptr_ty = llvm::cast<llvm::Type>(llvm::PointerType::get(*ctx->Context, 0));
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{ptr_ty});
  const auto operand = ctx->Builder.CreateLoad(operand_ty, fn->arg_begin(), "intrinsic.operand" + uid);
  const auto name = "result" + utils::Uid();
  const auto result = is_float
    ? ctx->Builder.CreateFCmpOEQ(operand, llvm::ConstantFP::get(operand_ty, value), name)
    : ctx->Builder.CreateICmpEQ(operand, llvm::ConstantInt::get(operand_ty, static_cast<std::uint64_t>(value)), name);
  ctx->Builder.CreateRet(result);
}

auto spp::codegen::fn_impls::ApplyAtomicRmwOp(
  AtomicRmwOp op) -> llvm::AtomicRMWInst::BinOp {
  switch (op) {
    case AtomicRmwOp::Xchg: return llvm::AtomicRMWInst::Xchg;
    case AtomicRmwOp::Add: return llvm::AtomicRMWInst::Add;
    case AtomicRmwOp::Sub: return llvm::AtomicRMWInst::Sub;
    case AtomicRmwOp::And: return llvm::AtomicRMWInst::And;
    case AtomicRmwOp::Nand: return llvm::AtomicRMWInst::Nand;
    case AtomicRmwOp::Or: return llvm::AtomicRMWInst::Or;
    case AtomicRmwOp::Xor: return llvm::AtomicRMWInst::Xor;
    case AtomicRmwOp::Max: return llvm::AtomicRMWInst::Max;
    case AtomicRmwOp::Min: return llvm::AtomicRMWInst::Min;
    case AtomicRmwOp::UMax: return llvm::AtomicRMWInst::UMax;
    case AtomicRmwOp::UMin: return llvm::AtomicRMWInst::UMin;
    case AtomicRmwOp::FAdd: return llvm::AtomicRMWInst::FAdd;
    case AtomicRmwOp::FSub: return llvm::AtomicRMWInst::FSub;
    case AtomicRmwOp::FMaximum: return llvm::AtomicRMWInst::FMaximum;
    case AtomicRmwOp::FMinimum: return llvm::AtomicRMWInst::FMinimum;
    default: Ice(std::format("Unsupported AtomicRmwOp type: {}", static_cast<int>(op)));
  }
}

/**
 * Read the value a "cmp" generic parameter of the enclosing function was bound to on this instantiation, as an atomic
 * ordering. Llvm fixes the ordering of an atomic operation when the instruction is built - there is no atomic
 * instruction that takes a runtime ordering - so the orderings are generic parameters of the atomic intrinsics rather
 * than function parameters, and their values are read from the instantiation's symbol. Reading them off the
 * "llvm::Function"'s arguments cannot work: an "llvm::Argument" is never an "llvm::ConstantInt", whatever the caller
 * passed.
 * @param sm The scope manager, positioned on the instantiated function's scope.
 * @param name The name of the generic parameter holding the ordering.
 * @return The atomic ordering this instantiation was created for.
 */
static auto AtomicOrderingOf(
  ScopeManager const *const sm, spp::Str const &name) -> llvm::AtomicOrdering {
  return static_cast<llvm::AtomicOrdering>(spp::codegen::fn_impls::CompParamU64(sm, name));
}

/**
 * The type an atomic operation on a value of "ty" is made at. Llvm's atomics need a whole number of bytes, so a "Bool"
 * ("i1") is operated on as the byte it is stored in, widened on the way in and read back from its low bit on the way
 * out ("ToAtomic", "FromAtomic"). Every operation on it leaves the byte 0 or 1, as a plain "Bool" load expects.
 */
static auto AtomicTy(
  LlvmCtx const *const ctx, llvm::Type *const ty) -> llvm::Type* {
  return ty->isIntegerTy(1) ? llvm::Type::getInt8Ty(*ctx->Context) : ty;
}

static auto ToAtomic(
  LlvmCtx *const ctx, llvm::Value *const value, llvm::Type *const atomic_ty) -> llvm::Value* {
  return value->getType() == atomic_ty ? value : ctx->Builder.CreateZExt(value, atomic_ty, "atomic.widen");
}

static auto FromAtomic(
  LlvmCtx *const ctx, llvm::Value *const value, llvm::Type *const ty) -> llvm::Value* {
  return value->getType() == ty ? value : ctx->Builder.CreateTrunc(value, ty, "atomic.narrow");
}

auto spp::codegen::fn_impls::SimpleAtomicFetchRmw(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, const AtomicRmwOp op) -> void {
  // "(&self, val: T, order: U8) -> T": a plain method (not a coroutine, and not a free "_inner" function), so its
  // "llvm::Function" is already declared/opened by the time this runs, and "self" is
  // already bound; no "SimpleCreateFn"/env indirection needed.
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);

  // "self" is "&Atom[T]" - a borrow, so its frame slot holds the *address* of the caller's "Atom[T]" instance, not
  // the instance itself; that address has to be loaded out before it can be used as a GEP base (see
  // "PostfixExpressionOperatorRuntimeMemberAccessAst::Stage11_CodeGen"'s "is_borrow" handling for the same rule).
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "atomic.fetch.self");
  const auto atom_ty = llvm::cast<llvm::StructType>(
    GetLlvmTypeOf(self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention(), ctx));
  const auto val_field_ptr = ctx->Builder.CreateStructGEP(atom_ty, self_ptr, 0, "atomic.fetch.val_ptr");
  const auto val_ty = atom_ty->getElementType(0);

  // "val" is the only non-"self" parameter; the ordering is a generic parameter.
  const auto val_param = proto->FnParamGroup->GetNonSelfParams()[0];
  const auto val_sym = sm->CurrentScope->FindVarSymbol(val_param->ExtractName().get());
  const auto val_arg = ctx->Builder.CreateLoad(val_ty, val_sym->LlvmInfo->Alloca, "atomic.fetch.operand");

  auto const &dl = ctx->Module->getDataLayout();
  const auto atomic_ty = AtomicTy(ctx, val_ty);
  const auto order = AtomicOrderingOf(sm, "order");
  const auto rmw = [&](const AtomicRmwOp rmw_op, llvm::Value *operand) {
    return ctx->Builder.CreateAtomicRMW(
      ApplyAtomicRmwOp(rmw_op), val_field_ptr, ToAtomic(ctx, operand, atomic_ty), dl.getABITypeAlign(atomic_ty), order);
  };

  // A "Bool" nand on its byte would leave ~1 there, which is no "Bool": "x nand true" is "x xor true", and "x nand
  // false" is "true", each one atomic operation that keeps the byte 0 or 1.
  if (op == AtomicRmwOp::Nand and val_ty->isIntegerTy(1)) {
    const auto fn = ctx->Builder.GetInsertBlock()->getParent();
    const auto flip_bb = llvm::BasicBlock::Create(*ctx->Context, "atomic.nand.flip", fn);
    const auto set_bb = llvm::BasicBlock::Create(*ctx->Context, "atomic.nand.set", fn);
    const auto true_val = llvm::ConstantInt::getTrue(*ctx->Context);
    ctx->Builder.CreateCondBr(val_arg, flip_bb, set_bb);
    ctx->Builder.SetInsertPoint(flip_bb);
    ctx->Builder.CreateRet(FromAtomic(ctx, rmw(AtomicRmwOp::Xor, true_val), val_ty));
    ctx->Builder.SetInsertPoint(set_bb);
    ctx->Builder.CreateRet(FromAtomic(ctx, rmw(AtomicRmwOp::Xchg, true_val), val_ty));
    return;
  }
  ctx->Builder.CreateRet(FromAtomic(ctx, rmw(op, val_arg), val_ty));
}

auto spp::codegen::fn_impls::SimpleCheckedFloatMath(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const FloatMathFn math) -> void {
  // Each function's intrinsic, the number it is reported by, and its arity.
  struct Spec {
    llvm::Intrinsic::IndependentIntrinsics Intrinsic;
    FloatOp Op;
    bool Binary;
  };
  const auto spec = [math]() -> Spec {
    switch (math) {
      case FloatMathFn::Exp: return {llvm::Intrinsic::exp, FloatOp::Exp, false};
      case FloatMathFn::Exp2: return {llvm::Intrinsic::exp2, FloatOp::Exp2, false};
      case FloatMathFn::Exp10: return {llvm::Intrinsic::exp10, FloatOp::Exp10, false};
      case FloatMathFn::Log: return {llvm::Intrinsic::log, FloatOp::Log, false};
      case FloatMathFn::Log2: return {llvm::Intrinsic::log2, FloatOp::Log2, false};
      case FloatMathFn::Log10: return {llvm::Intrinsic::log10, FloatOp::Log10, false};
      case FloatMathFn::Sin: return {llvm::Intrinsic::sin, FloatOp::Sin, false};
      case FloatMathFn::Cos: return {llvm::Intrinsic::cos, FloatOp::Cos, false};
      case FloatMathFn::Tan: return {llvm::Intrinsic::tan, FloatOp::Tan, false};
      case FloatMathFn::Asin: return {llvm::Intrinsic::asin, FloatOp::Asin, false};
      case FloatMathFn::Acos: return {llvm::Intrinsic::acos, FloatOp::Acos, false};
      case FloatMathFn::Atan: return {llvm::Intrinsic::atan, FloatOp::Atan, false};
      case FloatMathFn::Atan2: return {llvm::Intrinsic::atan2, FloatOp::Atan2, true};
      case FloatMathFn::Sinh: return {llvm::Intrinsic::sinh, FloatOp::Sinh, false};
      case FloatMathFn::Cosh: return {llvm::Intrinsic::cosh, FloatOp::Cosh, false};
      case FloatMathFn::Tanh: return {llvm::Intrinsic::tanh, FloatOp::Tanh, false};
      case FloatMathFn::Pow: return {llvm::Intrinsic::pow, FloatOp::Pow, true};
    }
    spp::Ice("not a float maths function");
  }();

  const auto uid = "." + utils::Uid();
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, spec.Binary ? Vec{ty, ty} : Vec{ty});
  const auto x = fn->arg_begin();
  const auto intrinsic_fn = llvm::Intrinsic::getOrInsertDeclaration(ctx->Module.get(), spec.Intrinsic, {ty});
  const auto result = spec.Binary
    ? ctx->Builder.CreateCall(intrinsic_fn, {x, fn->arg_begin() + 1}, "intrinsic.result" + uid)
    : ctx->Builder.CreateCall(intrinsic_fn, {x}, "intrinsic.result" + uid);

  // The poles, whose infinity is a division by zero (IEEE 754's divideByZero): a logarithm of zero, and zero to a
  // negative power. Every other infinity from these functions is an overflow ("exp(1000)").
  if (FloatChecksOn()) {
    const auto zero = llvm::ConstantFP::getZero(ty);
    const auto log_of_zero = [&]() -> llvm::Value* {
      return ctx->Builder.CreateFCmpOEQ(x, zero, "float.log_of_zero" + uid);
    };
    const auto zero_to_a_negative_power = [&]() -> llvm::Value* {
      return ctx->Builder.CreateAnd(
        ctx->Builder.CreateFCmpOEQ(x, zero), ctx->Builder.CreateFCmpOLT(fn->arg_begin() + 1, zero),
        "float.zero_to_a_negative_power" + uid);
    };
    const auto by_zero = [&]() -> llvm::function_ref<llvm::Value*()> {
      switch (math) {
        case FloatMathFn::Log:
        case FloatMathFn::Log2:
        case FloatMathFn::Log10: return log_of_zero;
        case FloatMathFn::Pow: return zero_to_a_negative_power;
        default: return {};
      }
    }();
    EmitFloatCheck(ctx, spec.Op, by_zero, result);
  }
  ctx->Builder.CreateRet(result);
}

auto spp::codegen::fn_impls::SimpleBinaryIntrinsicCall(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const llvm::Intrinsic::IndependentIntrinsics intrinsic) -> void {
  const auto uid = "." + utils::Uid();
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{ty, ty});
  const auto lhs = fn->arg_begin();
  const auto rhs = fn->arg_begin() + 1;
  const auto intrinsic_fn = llvm::Intrinsic::getOrInsertDeclaration(ctx->Module.get(), intrinsic, {ty});
  const auto result = ctx->Builder.CreateCall(intrinsic_fn, {lhs, rhs}, "intrinsic.result" + uid);
  ctx->Builder.CreateRet(result);
}

auto spp::codegen::fn_impls::SimpleBinaryIntrinsicCallOverflow(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const llvm::Intrinsic::IndependentIntrinsics intrinsic)
  -> void {
  // "ty" (per the dispatcher) is already the whole return type's own lowering - "(T, Bool)" is a literal struct, so
  // "ty" arrives as exactly "{T, i1}". "T" (the operand type "llvm.sadd.with.overflow" etc. actually take) is pulled
  // back out of that struct's first field, rather than needing a separate parameter lookup.
  const auto uid = "." + utils::Uid();
  const auto ret_ty = llvm::cast<llvm::StructType>(ty);
  const auto elem_ty = ret_ty->getElementType(0);
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ret_ty, Vec{elem_ty, elem_ty});
  const auto lhs = fn->arg_begin();
  const auto rhs = fn->arg_begin() + 1;
  auto op = BinOp::SAddChecked;
  switch (intrinsic) {
    case llvm::Intrinsic::sadd_with_overflow: op = BinOp::SAddChecked;
      break;
    case llvm::Intrinsic::uadd_with_overflow: op = BinOp::UAddChecked;
      break;
    case llvm::Intrinsic::ssub_with_overflow: op = BinOp::SSubChecked;
      break;
    case llvm::Intrinsic::usub_with_overflow: op = BinOp::USubChecked;
      break;
    case llvm::Intrinsic::smul_with_overflow: op = BinOp::SMulChecked;
      break;
    case llvm::Intrinsic::umul_with_overflow: op = BinOp::UMulChecked;
      break;
    default: Ice("not a checked arithmetic intrinsic");
  }

  // "ret_ty" is the named struct every "(T, Bool)" tuple shares, so the two halves are packed into one of those
  // rather than returned as whatever anonymous pair they were computed as - llvm compares struct types by identity,
  // not by layout, so an alike-looking "{T, i1}" is still a different type.
  const auto [value, overflowed] = EmitOverflowPair(ctx, op, lhs, rhs);
  auto packed = llvm::cast<llvm::Value>(llvm::PoisonValue::get(ret_ty));
  packed = ctx->Builder.CreateInsertValue(packed, value, {0}, "intrinsic.packed" + uid);
  packed = ctx->Builder.CreateInsertValue(packed, overflowed, {1}, "intrinsic.packed" + uid);
  ctx->Builder.CreateRet(packed);
}

auto spp::codegen::fn_impls::SimpleFloatRaised(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const BinOp op, const bool unary) -> void {
  // "ty" is "{T, i1}", as for the integer "*_overflow" intrinsics: "T" is its first field.
  const auto uid = "." + utils::Uid();
  const auto ret_ty = llvm::cast<llvm::StructType>(ty);
  const auto elem_ty = ret_ty->getElementType(0);
  const auto fn = SimpleCreateFn(
    sm, proto, meta, ctx, ret_ty, unary ? Vec<llvm::Type*>{elem_ty} : Vec<llvm::Type*>{elem_ty, elem_ty});
  const auto operands = unary
    ? Vec<llvm::Value*>{fn->arg_begin()}
    : Vec<llvm::Value*>{fn->arg_begin(), fn->arg_begin() + 1};
  const auto result = unary
    ? ApplyUnOp(ctx, UnOp::FSqrt, operands[0])
    : ApplyBinOp(ctx, op, operands[0], operands[1]);
  const auto raised = EmitFloatNotFinite(ctx, result);

  auto packed = llvm::cast<llvm::Value>(llvm::PoisonValue::get(ret_ty));
  packed = ctx->Builder.CreateInsertValue(packed, result, {0}, "intrinsic.packed" + uid);
  packed = ctx->Builder.CreateInsertValue(
    packed, raised, {1}, "intrinsic.packed" + uid);
  ctx->Builder.CreateRet(packed);
}

auto spp::codegen::fn_impls::SimpleUnaryIntrinsicCall(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const llvm::Intrinsic::IndependentIntrinsics intrinsic) -> void {
  const auto uid = "." + utils::Uid();
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{ty});
  const auto operand = fn->arg_begin();
  const auto intrinsic_fn = llvm::Intrinsic::getOrInsertDeclaration(ctx->Module.get(), intrinsic, {ty});
  const auto result = ctx->Builder.CreateCall(intrinsic_fn, {operand}, "intrinsic.result" + uid);
  ctx->Builder.CreateRet(result);
}

auto spp::codegen::fn_impls::SimpleBitCount(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const llvm::Intrinsic::IndependentIntrinsics intrinsic) -> void {
  // "ty" (per the dispatcher) is the return type "U32" - "T" is read off the "value" parameter instead, as each count
  // is declared at, and counts in, the operand's width.
  const auto value_param = proto->FnParamGroup->GetNonSelfParams()[0];
  const auto value_ty = GetLlvmTypeOf(
    TypeRef::Of(*value_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);

  // "ctlz" and "cttz" take whether zero is poison, and it is not:
  // zero counts the width. "ctpop" has no such flag. A count is
  // at most 256, so it fits the "U32" either way.
  const auto uid = "." + utils::Uid();
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{value_ty});
  auto args = Vec<llvm::Value*>{fn->arg_begin()};
  if (intrinsic != llvm::Intrinsic::ctpop) { args.emplace_back(ctx->Builder.getFalse()); }
  const auto intrinsic_fn = llvm::Intrinsic::getOrInsertDeclaration(ctx->Module.get(), intrinsic, {value_ty});
  const auto count = ctx->Builder.CreateCall(intrinsic_fn, args, "intrinsic.result" + uid);
  ctx->Builder.CreateRet(ctx->Builder.CreateZExtOrTrunc(count, ty, "intrinsic.count" + uid));
}

auto spp::codegen::fn_impls::SimpleFunnelShift(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const llvm::Intrinsic::IndependentIntrinsics intrinsic) -> void {
  // "ty" (per the dispatcher) is the return type "T". The distance is separately typed, as a shift's is
  // ("fshl[T, U](hi: T, lo: T, by: U)"), and llvm wants it as "T". The intrinsic takes it modulo the width, so a wider
  // one is reduced modulo the width first: truncating alone keeps it modulo 2^w, which only agrees for a power-of-two
  // width (llvm folds the "urem" to a mask there).
  const auto by_param = proto->FnParamGroup->GetNonSelfParams()[2];
  const auto by_ty = GetLlvmTypeOf(
    TypeRef::Of(*by_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);

  const auto uid = "." + utils::Uid();
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{ty, ty, by_ty});
  llvm::Value *by = fn->arg_begin() + 2;
  const auto width = ty->getIntegerBitWidth();
  if (by_ty->getIntegerBitWidth() > width) {
    by = ctx->Builder.CreateURem(by, llvm::ConstantInt::get(by_ty, width), "intrinsic.shift.mod" + uid);
  }
  by = ctx->Builder.CreateZExtOrTrunc(by, ty, "intrinsic.shift.by" + uid);
  const auto intrinsic_fn = llvm::Intrinsic::getOrInsertDeclaration(ctx->Module.get(), intrinsic, {ty});
  ctx->Builder.CreateRet(ctx->Builder.CreateCall(
    intrinsic_fn, {fn->arg_begin(), fn->arg_begin() + 1, by}, "intrinsic.result" + uid));
}

auto spp::codegen::fn_impls::SimpleWideMul(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const bool is_signed) -> void {
  // "ty" is "(T, T)": "T" is its first field. The product is taken at twice the width (sign- or zero-extended), so it
  // never overflows, then split into its low half (field 0, the wrapping product) and high half (field 1). llvm
  // lowers the "mul" of the extended operands to the target's widening multiply ("mul"/"imul" on x86-64, "umulh"/
  // "smulh" on aarch64).
  const auto uid = "." + utils::Uid();
  const auto ret_ty = llvm::cast<llvm::StructType>(ty);
  const auto elem_ty = ret_ty->getElementType(0);
  const auto width = elem_ty->getIntegerBitWidth();
  const auto wide_ty = llvm::IntegerType::get(*ctx->Context, width * 2);
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ret_ty, Vec{elem_ty, elem_ty});
  const auto extend = [&](llvm::Value *v) {
    return is_signed
      ? ctx->Builder.CreateSExt(v, wide_ty, "intrinsic.wide" + uid)
      : ctx->Builder.CreateZExt(v, wide_ty, "intrinsic.wide" + uid);
  };
  const auto product = ctx->Builder.CreateMul(
    extend(fn->arg_begin()), extend(fn->arg_begin() + 1), "intrinsic.product" + uid);
  const auto low = ctx->Builder.CreateTrunc(product, elem_ty, "intrinsic.low" + uid);
  const auto high = ctx->Builder.CreateTrunc(
    ctx->Builder.CreateLShr(product, width, "intrinsic.shifted" + uid), elem_ty, "intrinsic.high" + uid);

  auto packed = llvm::cast<llvm::Value>(llvm::PoisonValue::get(ret_ty));
  packed = ctx->Builder.CreateInsertValue(packed, low, {0}, "intrinsic.packed" + uid);
  packed = ctx->Builder.CreateInsertValue(packed, high, {1}, "intrinsic.packed" + uid);
  ctx->Builder.CreateRet(packed);
}

auto spp::codegen::fn_impls::SimpleBytesMask(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const bool match_byte) -> void {
  // "bytes_eq_mask[lanes](src, byte, index)" / "bytes_msb_mask[lanes](src, index)": the "lanes" bytes at "src +
  // index" (unaligned), tested each (equal to "byte", or top bit set), as a mask whose bit "i" is byte "i"'s result -
  // the layout of SSE2's "pmovmskb", which this lowers to on x86-64 for 16 lanes ("pcmpeqb" before it for the
  // equality form). A hash table's group scan reads its control bytes this way.
  const auto lanes = CompParamU64(sm, "lanes");
  if (lanes == 0 or lanes > 64) {
    Ice(std::format("bytes mask lane count must be 1 to 64 (a U64 mask), not {}", lanes));
  }

  const auto params = proto->FnParamGroup->GetAllParams();
  const auto uid = "." + utils::Uid();
  const auto i8_ty = llvm::Type::getInt8Ty(*ctx->Context);
  const auto vec_ty = llvm::FixedVectorType::get(i8_ty, static_cast<unsigned>(lanes));
  const auto size_ty = TargetSizeType(*ctx->Context);
  const auto at = MemOpsValue(sm, *params[match_byte ? 2 : 1], size_ty, ctx, "bytes.mask.index");
  const auto src = MemOpsAddress(sm, *params[0], at, ctx, "bytes.mask.src");
  const auto bytes = ctx->Builder.CreateAlignedLoad(vec_ty, src, llvm::MaybeAlign(1), "bytes.mask.bytes" + uid);

  const auto hits = match_byte
    ? ctx->Builder.CreateICmpEQ(
      bytes, ctx->Builder.CreateVectorSplat(
        static_cast<unsigned>(lanes), MemOpsValue(sm, *params[1], i8_ty, ctx, "bytes.mask.byte")),
      "bytes.mask.hits" + uid)
    : ctx->Builder.CreateICmpSLT(bytes, llvm::Constant::getNullValue(vec_ty), "bytes.mask.hits" + uid);
  const auto bits = ctx->Builder.CreateBitCast(
    hits, llvm::IntegerType::get(*ctx->Context, static_cast<unsigned>(lanes)), "bytes.mask.bits" + uid);
  ctx->Builder.CreateRet(ctx->Builder.CreateZExtOrTrunc(bits, ty, "bytes.mask" + uid));
}

auto spp::codegen::fn_impls::SimplePrefetch(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *, const bool for_write) -> void {
  // "prefetch_read[T, locality](src, index)" / "prefetch_write": llvm's "prefetch" of the "T" at "src + index"
  // (counted in "T"s), into the data cache. "locality" is llvm's own scale: 0 (no temporal locality, used once) to 3
  // (keep in every cache level). A hint only: on a target without a prefetch it is dropped, and it never faults.
  const auto locality = CompParamU64(sm, "locality");
  if (locality > 3) {
    Ice(std::format("prefetch locality must be 0 to 3, not {}", locality));
  }

  const auto params = proto->FnParamGroup->GetAllParams();
  const auto i32_ty = llvm::Type::getInt32Ty(*ctx->Context);
  const auto t_ast = TypeIdentifierAst::FromString("T");
  const auto elem_ty = GetLlvmTypeOf(TypeRef::Of(*t_ast, *sm->CurrentScope), ctx);
  const auto at = MemOpsValue(sm, *params[1], TargetSizeType(*ctx->Context), ctx, "prefetch.index");
  const auto addr = MemOpsAddress(sm, *params[0], at, ctx, "prefetch.addr", elem_ty);
  const auto prefetch_fn = llvm::Intrinsic::getOrInsertDeclaration(
    ctx->Module.get(), llvm::Intrinsic::prefetch, {addr->getType()});
  ctx->Builder.CreateCall(prefetch_fn, {
    addr,
    llvm::ConstantInt::get(i32_ty, for_write ? 1 : 0),
    llvm::ConstantInt::get(i32_ty, locality),
    llvm::ConstantInt::get(i32_ty, 1)});
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::SimpleGetValue(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, llvm::Value *val) -> void {
  ignore = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{ty});
  ctx->Builder.CreateRet(val);
}

// =========================================================================================================
// Layer 2b: coroutine-specific shared helpers.
// =========================================================================================================

auto spp::codegen::fn_impls::SimpleCoroIter(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, const bool reverse) -> void {
  // "self" is taken by move, so its slot holds the array itself (not a pointer to one, as a borrowed "self" would):
  // each element is moved out of it in place into the yield slot, one "gen" per element, unrolled over the
  // compile-time length.
  using asts::generate::common_types_precompiled::SELF_VAR;
  using analyse::utils::drop_utils::OwnedValue;
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto self_ptr = self_sym->LlvmInfo->Alloca;
  const auto arr_ty = llvm::cast<llvm::ArrayType>(
    GetLlvmTypeOf(self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention(), ctx));
  const auto elem_ty = arr_ty->getElementType();
  const auto n = arr_ty->getNumElements();
  auto i = 0uz;

  struct CustomExpr : ExpressionAst {
    SPP_AST_KEY_FUNCTIONS_DEFAULT_IMPL
    SPP_AST_KIND(ExpressionAst)

    std::size_t const &I;
    llvm::ArrayType *ArrTy;
    llvm::Type *ElemTy;
    llvm::Value *SelfPtr;

    CustomExpr(std::size_t const &i, llvm::ArrayType *arr_ty, llvm::Type *elem_ty, llvm::Value *self_ptr)
      : I(i), ArrTy(arr_ty), ElemTy(elem_ty), SelfPtr(self_ptr) {}

    auto Stage11_CodeGen(ScopeManager *, CompilerMetaData *,
      LlvmCtx *ctx) -> llvm::Value* override {
      const auto idx_0 = llvm::ConstantInt::get(llvm::Type::getInt64Ty(*ctx->Context), 0uz);
      const auto idx_i = llvm::ConstantInt::get(llvm::Type::getInt64Ty(*ctx->Context), I);
      const auto shift = ctx->Builder.CreateInBoundsGEP(ArrTy, SelfPtr, {idx_0, idx_i});
      return ctx->Builder.CreateLoad(ElemTy, shift);
    }
  };

  const auto mock_gen = MakeUnique<GenExpressionAst>(
    nullptr, nullptr, MakeUnique<CustomExpr>(i, arr_ty, elem_ty, self_ptr));

  // Analysis never sees this "gen", so what the frame still owns at each suspension is given here: "self", less the
  // elements yielded so far, named as an array's parts are ("0", "1", ...). Destroyed there, the frame drops the rest.
  auto moved = Vec<Vec<spp::utils::InternedId>>();
  for (auto j = 0uz; j < n; ++j) {
    i = reverse ? n - 1 - j : j;
    moved.push_back({spp::utils::Intern(std::to_string(i))});
    mock_gen->SetOwnedAtSuspend({{OwnedValue{.Name = SELF_VAR, .Moved = moved}}});
    mock_gen->Stage11_CodeGen(sm, meta, ctx);
  }
}

auto spp::codegen::fn_impls::SimpleCoroViewIter(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, const bool reverse, const bool borrow) -> void {
  // A view is a "{data, length}" pair, and the length is a runtime value, so there is no count to unroll against the
  // way there is for an array. This emits the loop instead, with the suspend point inside the body: the counter is an
  // entry-block alloca, so the coroutine passes give it a frame slot and it holds its value across each suspend.
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto size_ty = TargetSizeType(*ctx->Context);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "view.iter.self" + uid);

  const auto view_type_ref = self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto view_type_sym = view_type_ref.Symbol;
  const auto view_llvm_type = llvm::cast<llvm::StructType>(GetLlvmTypeOf(view_type_ref, ctx));

  const auto elem_ref = view_type_sym->TypeArgRef("T");
  const auto elem_llvm_type = elem_ref.Symbol != nullptr
    ? GetLlvmTypeOf(elem_ref, ctx)
    : llvm::Type::getInt8Ty(*ctx->Context);

  const auto data_idx = GetPhysicalFieldIndex(*view_type_sym->LlvmInfo, 0);
  const auto length_idx = GetPhysicalFieldIndex(*view_type_sym->LlvmInfo, 1);

  // Both fields are read once, up front: the view itself is not modified by iterating it, so re-reading them each
  // time around would only add loads the optimizer has to prove redundant.
  const auto data = ctx->Builder.CreateLoad(
    ptr_ty, ctx->Builder.CreateStructGEP(view_llvm_type, self_ptr, data_idx, "view.iter.data_ptr" + uid),
    "view.iter.data" + uid);
  const auto length = ctx->Builder.CreateLoad(
    size_ty, ctx->Builder.CreateStructGEP(view_llvm_type, self_ptr, length_idx, "view.iter.length_ptr" + uid),
    "view.iter.length" + uid);

  // Counted down from the length when reversed, so that one counter drives both directions and neither can run past
  // the end: forwards yields index "i" while "i < length", backwards yields index "i - 1" while "i > 0".
  const auto counter = LlvmEntryAlloca(size_ty, "view.iter.counter" + uid, ctx);
  ctx->Builder.CreateStore(
    reverse ? static_cast<llvm::Value*>(length) : llvm::ConstantInt::get(size_ty, 0), counter);

  const auto fn = ctx->Builder.GetInsertBlock()->getParent();
  const auto cond_bb = llvm::BasicBlock::Create(*ctx->Context, "view.iter.cond" + uid, fn);
  const auto body_bb = llvm::BasicBlock::Create(*ctx->Context, "view.iter.body" + uid, fn);
  const auto exit_bb = llvm::BasicBlock::Create(*ctx->Context, "view.iter.exit" + uid, fn);

  ctx->Builder.CreateBr(cond_bb);
  ctx->Builder.SetInsertPoint(cond_bb);
  const auto counter_val = ctx->Builder.CreateLoad(size_ty, counter, "view.iter.i" + uid);
  const auto more = reverse
    ? ctx->Builder.CreateICmpUGT(counter_val, llvm::ConstantInt::get(size_ty, 0), "view.iter.more" + uid)
    : ctx->Builder.CreateICmpULT(counter_val, length, "view.iter.more" + uid);
  ctx->Builder.CreateCondBr(more, body_bb, exit_bb);

  // The index the current step yields, filled in below and read by the yielded expression when the "gen" runs.
  auto index = static_cast<llvm::Value*>(nullptr);

  struct CustomExpr : ExpressionAst {
    SPP_AST_KEY_FUNCTIONS_DEFAULT_IMPL
    SPP_AST_KIND(ExpressionAst)

    decltype(index) &_Index;
    decltype(data) &_Data;
    decltype(uid) &_Uid;
    llvm::Type *_ElemTy;
    bool _Borrow;

    CustomExpr(
      decltype(index) &index, decltype(data) &data, decltype(uid) &uid, llvm::Type *elem_ty, const bool borrow)
      : _Index(index), _Data(data), _Uid(uid), _ElemTy(elem_ty), _Borrow(borrow) {}

    auto Stage11_CodeGen(ScopeManager *, CompilerMetaData *,
      LlvmCtx *ctx) -> llvm::Value* override {
      // Indexed over the element type, so one step of the index advances by one element rather than by one byte.
      const auto shift = ctx->Builder.CreateInBoundsGEP(_ElemTy, _Data, {_Index}, "view.iter.elem_ptr" + _Uid);
      return _Borrow
        ? shift
        : static_cast<llvm::Value*>(ctx->Builder.CreateLoad(_ElemTy, shift, "view.iter.elem" + _Uid));
    }
  };

  const auto mock_gen = MakeUnique<GenExpressionAst>(
    nullptr, nullptr, MakeUnique<CustomExpr>(index, data, uid, elem_llvm_type, borrow));

  ctx->Builder.SetInsertPoint(body_bb);
  const auto next = reverse
    ? ctx->Builder.CreateSub(counter_val, llvm::ConstantInt::get(size_ty, 1), "view.iter.next" + uid)
    : ctx->Builder.CreateAdd(counter_val, llvm::ConstantInt::get(size_ty, 1), "view.iter.next" + uid);
  index = reverse ? next : counter_val;

  // Advanced before suspending, so the slot already holds the next step when the caller resumes.
  ctx->Builder.CreateStore(next, counter);
  mock_gen->Stage11_CodeGen(sm, meta, ctx);

  // The "gen" leaves the builder in the block the coroutine resumes into, which is where the loop closes - branching
  // from "body_bb" would put the back edge before the suspend point instead of after it.
  ctx->Builder.CreateBr(cond_bb);
  ctx->Builder.SetInsertPoint(exit_bb);
}

auto spp::codegen::fn_impls::YieldRaw(
  llvm::Value *value, ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> void {
  // An expression that lowers to "value", yielded by a "gen" as written s++ would yield one.
  struct RawExpr : ExpressionAst {
    SPP_AST_KEY_FUNCTIONS_DEFAULT_IMPL
    SPP_AST_KIND(ExpressionAst)

    llvm::Value *Value;

    explicit RawExpr(llvm::Value *value) : Value(value) {}

    auto Stage11_CodeGen(ScopeManager *, CompilerMetaData *, LlvmCtx *) -> llvm::Value* override {
      return Value;
    }
  };

  const auto mock_gen = MakeUnique<GenExpressionAst>(nullptr, nullptr, MakeUnique<RawExpr>(value));
  mock_gen->Stage11_CodeGen(sm, meta, ctx);
}

auto spp::codegen::fn_impls::SimpleCoroDynNarrow(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx) -> void {
  // "w" is a borrow of a "dyn" type, whose slot holds the "{data, vtable}" pair: the data pointer is the borrow of the
  // concrete type, unchecked (the caller has checked, "is_exactly").
  const auto pair = MemOpsValue(sm, *proto->FnParamGroup->GetAllParams()[0], DynBorrowType(ctx), ctx, "dyn.narrow.pair");
  YieldRaw(ctx->Builder.CreateExtractValue(pair, {0}, "dyn.narrow.data"), sm, meta, ctx);
}

auto spp::codegen::fn_impls::StdDynamicIsExactly(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // A value is exactly a "Derived" when its vtable is "Derived"'s for "dyn Base": every vtable for one pair is the one
  // global (no "unnamed_addr", so never merged with another of the same contents).
  const auto derived = TypeRef::Of(*TypeIdentifierAst::FromString("Derived"), *sm->CurrentScope);
  const auto base = TypeRef::Of(*TypeIdentifierAst::FromString("Base"), *sm->CurrentScope);
  const auto pair = MemOpsValue(
    sm, *proto->FnParamGroup->GetAllParams()[0], DynBorrowType(ctx), ctx, "dyn.is_exactly.pair");
  const auto vtable = ctx->Builder.CreateExtractValue(pair, {1}, "dyn.is_exactly.vtable");
  const auto expected = DynVtableFor(derived, base, *sm, ctx);
  ctx->Builder.CreateRet(ctx->Builder.CreateICmpEQ(vtable, expected, "dyn.is_exactly"));
}

auto spp::codegen::fn_impls::StdDynamicNarrowPointer(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // "p" by value: its slot holds the "{data, vtable}" pair, of which a "NonNull[Derived]" is the data pointer alone.
  const auto pair = MemOpsValue(
    sm, *proto->FnParamGroup->GetAllParams()[0], DynBorrowType(ctx), ctx, "dyn.narrow_pointer.pair");
  ctx->Builder.CreateRet(ctx->Builder.CreateExtractValue(pair, {0}, "dyn.narrow_pointer"));
}

auto spp::codegen::fn_impls::SimpleCoroNonNullFwd(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx) -> void {
  // The NonNull[T] type can forward to &T/&mut T - modelled as a
  // pointer to the T type, stored within the NonNull[T]. Use two
  // loads, because there are two levels to go through: "NonNull[T]"
  // lowers to a pointer, but this takes it as "&self", so the
  // parameter is a pointer to *that*.
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_slot = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "non_null.fwd.self");

  // A "NonNull[dyn T]" is the "{data, vtable}" pair, which is just what a "&dyn T" is, so the pair is forwarded whole.
  const auto t_ref = TypeRef::Of(*TypeIdentifierAst::FromString("T"), *sm->CurrentScope);
  const auto pointee_is_dyn = analyse::utils::type_predicates::IsTypeDyn(t_ref, *sm->CurrentScope);
  llvm::Value *self_ptr = ctx->Builder.CreateLoad(
    pointee_is_dyn ? static_cast<llvm::Type*>(DynBorrowType(ctx)) : ptr_ty, self_slot, "non_null.fwd.data");
  YieldRaw(self_ptr, sm, meta, ctx);
}

auto spp::codegen::fn_impls::SimpleCoroViewSlice(
  SPP_LLVM_FUNC_INFO,
  LlvmCtx *ctx)
  -> void {
  // To slice a view, we need to GEP in the "from" and
  // "upto" pointers, and return the memory between.
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "view.self" + uid);

  // Extract the "from" and "upto" from the symbol's alloca storage in the symbol table. Taken from the parameters
  // without "self", because "self" is a parameter too - indexing the whole group reads "self" as "from" and "from" as
  // "upto", which slices from wherever the view happens to be stored.
  const auto value_params = proto->FnParamGroup->GetNonSelfParams();
  const auto from_param = value_params[0]->ExtractName();
  const auto upto_param = value_params[1]->ExtractName();

  const auto from_alloca = sm->CurrentScope->FindVarSymbol(from_param.get(), true)->LlvmInfo->Alloca;
  const auto upto_alloca = sm->CurrentScope->FindVarSymbol(upto_param.get(), true)->LlvmInfo->Alloca;

  const auto view_type_ref = self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto view_type_sym = view_type_ref.Symbol;
  const auto view_llvm_type = llvm::cast<llvm::StructType>(GetLlvmTypeOf(view_type_ref, ctx));

  const auto elem_ref = view_type_sym->TypeArgRef("T");
  const auto elem_llvm_type = elem_ref.Symbol != nullptr
    ? GetLlvmTypeOf(elem_ref, ctx)
    : llvm::Type::getInt8Ty(*ctx->Context);

  const auto data_idx = GetPhysicalFieldIndex(*view_type_sym->LlvmInfo, 0);
  const auto length_idx = GetPhysicalFieldIndex(*view_type_sym->LlvmInfo, 1);

  struct CustomExpr : ExpressionAst {
    SPP_AST_KEY_FUNCTIONS_DEFAULT_IMPL
    SPP_AST_KIND(ExpressionAst)

    decltype(from_alloca) &_FromAlloca;
    decltype(upto_alloca) &_UptoAlloca;
    decltype(self_ptr) &_SelfPtr;
    decltype(uid) &_Uid;
    llvm::StructType *_ViewTy;
    llvm::Type *_ElemTy;
    std::uint32_t _DataIdx;
    std::uint32_t _LengthIdx;

    CustomExpr(
      decltype(from_alloca) &from_alloca, decltype(upto_alloca) &upto_alloca, decltype(self_ptr) &self_ptr,
      decltype(uid) &uid, llvm::StructType *view_ty, llvm::Type *elem_ty, const std::uint32_t data_idx,
      const std::uint32_t length_idx)
      : _FromAlloca(from_alloca), _UptoAlloca(upto_alloca), _SelfPtr(self_ptr), _Uid(uid), _ViewTy(view_ty),
        _ElemTy(elem_ty), _DataIdx(data_idx), _LengthIdx(length_idx) {}

    auto Stage11_CodeGen(ScopeManager *sm, CompilerMetaData *meta,
      LlvmCtx *ctx) -> llvm::Value* override {
      // Read the bounds out of the parameters' storage.
      const auto size_ty = TargetSizeType(*ctx->Context);
      const auto from_val = ctx->Builder.CreateLoad(size_ty, _FromAlloca, "view.slice.from_val" + _Uid);
      const auto upto_val = ctx->Builder.CreateLoad(size_ty, _UptoAlloca, "view.slice.upto_val" + _Uid);

      // The data the view spans, read out of its first field.
      const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
      const auto self_data_ptr = ctx->Builder.CreateStructGEP(
        _ViewTy, _SelfPtr, _DataIdx, "view.slice.self_data_ptr" + _Uid);
      const auto self_data = ctx->Builder.CreateLoad(ptr_ty, self_data_ptr, "view.slice.self_data" + _Uid);
      const auto self_length = ctx->Builder.CreateLoad(
        size_ty, ctx->Builder.CreateStructGEP(_ViewTy, _SelfPtr, _LengthIdx, "view.slice.self_length_ptr" + _Uid),
        "view.slice.self_length" + _Uid);

      // Both bounds are checked before either is used: a slice
      // that ends before it starts would wrap its length, and
      // one ending past the view would span memory it does not
      // own. Each failure reports both numbers it compared.
      const auto fn = ctx->Builder.GetInsertBlock()->getParent();
      const auto order_ok_bb = llvm::BasicBlock::Create(*ctx->Context, "view.slice.order_ok" + _Uid, fn);
      const auto order_bad_bb = llvm::BasicBlock::Create(*ctx->Context, "view.slice.order_bad" + _Uid, fn);
      ctx->Builder.CreateCondBr(
        ctx->Builder.CreateICmpULE(from_val, upto_val, "view.slice.in_order" + _Uid), order_ok_bb, order_bad_bb);
      ctx->Builder.SetInsertPoint(order_bad_bb);
      EmitCheckFailed(ctx, RuntimeCheck::SliceOrder, from_val, upto_val);

      ctx->Builder.SetInsertPoint(order_ok_bb);
      const auto end_ok_bb = llvm::BasicBlock::Create(*ctx->Context, "view.slice.end_ok" + _Uid, fn);
      const auto end_bad_bb = llvm::BasicBlock::Create(*ctx->Context, "view.slice.end_bad" + _Uid, fn);
      ctx->Builder.CreateCondBr(
        ctx->Builder.CreateICmpULE(upto_val, self_length, "view.slice.end_in_bounds" + _Uid), end_ok_bb, end_bad_bb);
      ctx->Builder.SetInsertPoint(end_bad_bb);
      EmitCheckFailed(ctx, RuntimeCheck::SliceEnd, upto_val, self_length);
      ctx->Builder.SetInsertPoint(end_ok_bb);

      // A slice is a new view over the same storage: its data
      // starts "from" elements along, and it is "upto - from"
      // elements long. Indexing is over the element type, so
      // that one index advances by one element rather than by
      // one byte.
      const auto slice_data = ctx->Builder.CreateInBoundsGEP(
        _ElemTy, self_data, {from_val}, "view.slice.data" + _Uid);
      const auto slice_length = ctx->Builder.CreateSub(upto_val, from_val, "view.slice.length" + _Uid);

      // The coroutine yields "&View[T]", so what leaves here
      // is the address of that new view rather than the view
      // itself. It lives in the frame, which the caller owns
      // for as long as the borrow does.
      const auto slice = LlvmEntryAlloca(_ViewTy, "view.slice.slice" + _Uid, ctx);
      ctx->Builder.CreateStore(
        slice_data, ctx->Builder.CreateStructGEP(_ViewTy, slice, _DataIdx, "view.slice.data_ptr" + _Uid));
      ctx->Builder.CreateStore(
        slice_length, ctx->Builder.CreateStructGEP(_ViewTy, slice, _LengthIdx, "view.slice.length_ptr" + _Uid));

      return slice;
    }
  };

  const auto mock_gen = MakeUnique<GenExpressionAst>(
    nullptr, nullptr, MakeUnique<CustomExpr>(
      from_alloca, upto_alloca, self_ptr, uid,
      view_llvm_type, elem_llvm_type, data_idx, length_idx));
  mock_gen->Stage11_CodeGen(sm, meta, ctx);
}

auto spp::codegen::fn_impls::SimpleCoroContiguousFwd(
  SPP_LLVM_FUNC_INFO,
  LlvmCtx *const ctx,
  llvm::Value *const data,
  llvm::Value *const length)
  -> void {
  // The view type is taken from what the coroutine yields rather than rebuilt from the element type, because what is
  // written here has to be the same "View[T]" the caller resolved - a freshly built one has no symbol in this scope.
  const auto uid = "." + utils::Uid();
  auto view_type_ref = TypeRef::Of(*proto->ReturnType, *sm->CurrentScope).WithoutConvention();
  if (const auto yield = view_type_ref.Symbol->TypeArgRef("Yield"); yield.Symbol != nullptr) {
    view_type_ref = yield.WithoutConvention();
  }
  const auto view_type_sym = view_type_ref.Symbol;
  const auto view_llvm_type = llvm::cast<llvm::StructType>(GetLlvmTypeOf(view_type_ref, ctx));
  const auto data_idx = GetPhysicalFieldIndex(*view_type_sym->LlvmInfo, 0);
  const auto length_idx = GetPhysicalFieldIndex(*view_type_sym->LlvmInfo, 1);

  struct CustomExpr final : ExpressionAst {
    SPP_AST_KEY_FUNCTIONS_DEFAULT_IMPL
    SPP_AST_KIND(ExpressionAst)

    llvm::Value *_Data;
    llvm::Value *_Length;
    llvm::StructType *_ViewTy;
    std::uint32_t _DataIdx;
    std::uint32_t _LengthIdx;
    Str _Uid;

    CustomExpr(
      llvm::Value *const data, llvm::Value *const length, llvm::StructType *const view_ty,
      const std::uint32_t data_idx, const std::uint32_t length_idx, Str uid)
      : _Data(data), _Length(length), _ViewTy(view_ty), _DataIdx(data_idx), _LengthIdx(length_idx),
        _Uid(std::move(uid)) {}

    auto Stage11_CodeGen(ScopeManager *, CompilerMetaData *,
      LlvmCtx *ctx) -> llvm::Value* override {
      const auto view = LlvmEntryAlloca(_ViewTy, "fwd.view" + _Uid, ctx);
      ctx->Builder.CreateStore(
        _Data, ctx->Builder.CreateStructGEP(_ViewTy, view, _DataIdx, "fwd.view.data_ptr" + _Uid));
      ctx->Builder.CreateStore(
        _Length, ctx->Builder.CreateStructGEP(_ViewTy, view, _LengthIdx, "fwd.view.length_ptr" + _Uid));
      return view;
    }
  };

  const auto mock_gen = MakeUnique<GenExpressionAst>(
    nullptr, nullptr, MakeUnique<CustomExpr>(data, length, view_llvm_type, data_idx, length_idx, uid));
  mock_gen->Stage11_CodeGen(sm, meta, ctx);
}

auto spp::codegen::fn_impls::SimpleCoroArrayFwd(
  SPP_LLVM_FUNC_INFO,
  LlvmCtx *const ctx)
  -> void {
  // "Arr[T, n]" lowers to an llvm "[n x T]" held inline, so the view over it is the array's own address paired with
  // the length the type itself carries. Nothing is read out of "self": the borrow it arrives as is already the
  // address of the first element.
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "array.fwd.self" + uid);

  const auto arr_type_ref = self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto arr_llvm_type = llvm::cast<llvm::ArrayType>(GetLlvmTypeOf(arr_type_ref, ctx));

  const auto data = ctx->Builder.CreateConstInBoundsGEP2_64(
    arr_llvm_type, self_ptr, 0, 0, "array.fwd.data" + uid);
  const auto length = llvm::ConstantInt::get(
    TargetSizeType(*ctx->Context), arr_llvm_type->getNumElements());
  SimpleCoroContiguousFwd(sm, proto, meta, ctx, data, length);
}

auto spp::codegen::fn_impls::SimpleCoroVectorFwd(
  SPP_LLVM_FUNC_INFO,
  LlvmCtx *const ctx)
  -> void {
  // A vector's elements live in its "buffer", a "RawBuf[T, A]" whose first attribute is the pointer to them. The live
  // region is "[0, length)": "start" only ever moves for the by-value move-iterator, which consumes the vector, so no
  // forwarded view can observe it non-zero.
  using analyse::utils::type_members::GetAllAttrs;
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto size_ty = TargetSizeType(*ctx->Context);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "vector.fwd.self" + uid);

  const auto vec_type_ref = self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto vec_type_sym = vec_type_ref.Symbol;
  const auto vec_llvm_type = llvm::cast<llvm::StructType>(GetLlvmTypeOf(vec_type_ref, ctx));
  const auto buffer_idx = GetPhysicalFieldIndex(*vec_type_sym->LlvmInfo, 0);
  const auto length_idx = GetPhysicalFieldIndex(*vec_type_sym->LlvmInfo, 1);

  // The buffer lays its own fields out independently of the vector's, so its pointer is reached through its own map
  // rather than assumed to have stayed first.
  const auto buffer_type_ref = spp::get<1>(GetAllAttrs(*vec_type_sym)[0]).WithoutConvention();
  const auto buffer_type_sym = buffer_type_ref.Symbol;
  const auto buffer_llvm_type = llvm::cast<llvm::StructType>(GetLlvmTypeOf(buffer_type_ref, ctx));
  const auto buffer_ptr_idx = GetPhysicalFieldIndex(*buffer_type_sym->LlvmInfo, 0);

  const auto buffer = ctx->Builder.CreateStructGEP(
    vec_llvm_type, self_ptr, buffer_idx, "vector.fwd.buffer" + uid);
  const auto data = ctx->Builder.CreateLoad(
    ptr_ty, ctx->Builder.CreateStructGEP(buffer_llvm_type, buffer, buffer_ptr_idx, "vector.fwd.data_ptr" + uid),
    "vector.fwd.data" + uid);
  const auto length = ctx->Builder.CreateLoad(
    size_ty, ctx->Builder.CreateStructGEP(vec_llvm_type, self_ptr, length_idx, "vector.fwd.length_ptr" + uid),
    "vector.fwd.length" + uid);
  SimpleCoroContiguousFwd(sm, proto, meta, ctx, data, length);
}

auto spp::codegen::fn_impls::SimpleCoroViewIndex(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx) -> void {
  // To index a view, we need to GEP in the "from" and
  // "upto" pointers, and return the memory between.
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "view.self" + uid);

  // Extract the "index" from the symbol's alloca storage in the symbol table. Taken from the parameters without
  // "self", because "self" is a parameter too - indexing the whole group reads "self" as the index, and steps into
  // the view by wherever it happens to be stored.
  const auto idx_param = proto->FnParamGroup->GetNonSelfParams()[0]->ExtractName();
  const auto idx_alloca = sm->CurrentScope->FindVarSymbol(idx_param.get(), true)->LlvmInfo->Alloca;

  // The element being indexed lives in the buffer the view spans, not in the view itself, so the view's own fields
  // have to be read to reach it: its data pointer to step from, its length to check against.
  const auto view_type_ref = self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto view_type_sym = view_type_ref.Symbol;
  const auto view_llvm_type = llvm::cast<llvm::StructType>(GetLlvmTypeOf(view_type_ref, ctx));

  const auto elem_ref = view_type_sym->TypeArgRef("T");
  const auto elem_llvm_type = elem_ref.Symbol != nullptr
    ? GetLlvmTypeOf(elem_ref, ctx)
    : llvm::Type::getInt8Ty(*ctx->Context);

  const auto data_idx = GetPhysicalFieldIndex(*view_type_sym->LlvmInfo, 0);
  const auto length_idx = GetPhysicalFieldIndex(*view_type_sym->LlvmInfo, 1);

  struct CustomExpr : ExpressionAst {
    SPP_AST_KEY_FUNCTIONS_DEFAULT_IMPL
    SPP_AST_KIND(ExpressionAst)

    decltype(idx_alloca) &_IdxAlloca;
    decltype(self_ptr) &_SelfPtr;
    decltype(uid) &_Uid;
    llvm::StructType *_ViewTy;
    llvm::Type *_ElemTy;
    std::uint32_t _DataIdx;
    std::uint32_t _LengthIdx;

    CustomExpr(
      decltype(idx_alloca) &idx_alloca, decltype(self_ptr) &self_ptr, decltype(uid) &uid,
      llvm::StructType *view_ty, llvm::Type *elem_ty, const std::uint32_t data_idx, const std::uint32_t length_idx) :
      _IdxAlloca(idx_alloca), _SelfPtr(self_ptr), _Uid(uid), _ViewTy(view_ty), _ElemTy(elem_ty), _DataIdx(data_idx),
      _LengthIdx(length_idx) {}

    auto Stage11_CodeGen(ScopeManager *sm, CompilerMetaData *meta,
      LlvmCtx *ctx) -> llvm::Value* override {
      const auto size_ty = TargetSizeType(*ctx->Context);
      const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
      const auto idx_val = ctx->Builder.CreateLoad(size_ty, _IdxAlloca, "view.index.idx_val" + _Uid);

      // The data the view spans and how much of it there is, read out of the view's own two fields.
      const auto self_data = ctx->Builder.CreateLoad(
        ptr_ty, ctx->Builder.CreateStructGEP(_ViewTy, _SelfPtr, _DataIdx, "view.index.data_ptr" + _Uid),
        "view.index.data" + _Uid);
      const auto self_length = ctx->Builder.CreateLoad(
        size_ty, ctx->Builder.CreateStructGEP(_ViewTy, _SelfPtr, _LengthIdx, "view.index.length_ptr" + _Uid),
        "view.index.length" + _Uid);

      // Out of bounds aborts rather than returning something: the contract is that an out-of-range index aborts,
      // and "get_ref"/"get_mut" are the accessors that answer with "None" instead. Both numbers are reported, because
      // being told only that one of them was out of range leaves the reader to find both by hand.
      const auto fn = ctx->Builder.GetInsertBlock()->getParent();
      const auto ok_bb = llvm::BasicBlock::Create(*ctx->Context, "view.index.ok" + _Uid, fn);
      const auto oob_bb = llvm::BasicBlock::Create(*ctx->Context, "view.index.oob" + _Uid, fn);
      ctx->Builder.CreateCondBr(
        ctx->Builder.CreateICmpULT(idx_val, self_length, "view.index.in_bounds" + _Uid), ok_bb, oob_bb);

      ctx->Builder.SetInsertPoint(oob_bb);
      EmitCheckFailed(ctx, RuntimeCheck::Index, idx_val, self_length);

      // Indexed over the element type, so one step of the index advances by one element rather than by one byte.
      ctx->Builder.SetInsertPoint(ok_bb);
      return ctx->Builder.CreateInBoundsGEP(_ElemTy, self_data, {idx_val}, "view.index.elem_ptr" + _Uid);
    }
  };

  const auto mock_gen = MakeUnique<GenExpressionAst>(
    nullptr, nullptr, MakeUnique<CustomExpr>(
      idx_alloca, self_ptr, uid, view_llvm_type, elem_llvm_type, data_idx, length_idx));
  mock_gen->Stage11_CodeGen(sm, meta, ctx);
}

// =========================================================================================================
// Layer 3: fixed values (SimpleGetValue)
//
// Only the builtins with a lowering of their own are written in Layer 3. One that is a single call to a Layer 2
// builder is bound to it where it is registered ("builtins.cpp": "Binop", "UnaryIntrinsic", "AtomicRmw", ...).
// =========================================================================================================

auto spp::codegen::fn_impls::StdArrayNew(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  // The array starts out uninitialized rather than zero-filled; callers that need defined contents go through
  // "new_filled"/"fill", which "mem_set" over this value afterwards.
  const auto val = llvm::UndefValue::get(ty);
  SimpleGetValue(sm, proto, meta, ctx, ty, val);
}

auto spp::codegen::fn_impls::StdNumFloatNegOne(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  const auto val = llvm::ConstantFP::get(ty, -1.0);
  SimpleGetValue(sm, proto, meta, ctx, ty, val);
}

auto spp::codegen::fn_impls::StdNumFloatZero(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  const auto val = llvm::ConstantFP::get(ty, 0.0);
  SimpleGetValue(sm, proto, meta, ctx, ty, val);
}

auto spp::codegen::fn_impls::StdNumFloatOne(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  const auto val = llvm::ConstantFP::get(ty, 1.0);
  SimpleGetValue(sm, proto, meta, ctx, ty, val);
}

auto spp::codegen::fn_impls::StdNumIntNegOne(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  // All-ones bit pattern is "-1" in two's complement, for any width.
  const auto val = llvm::ConstantInt::get(ty, llvm::APInt::getAllOnes(ty->getIntegerBitWidth()));
  SimpleGetValue(sm, proto, meta, ctx, ty, val);
}

auto spp::codegen::fn_impls::StdNumIntZero(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  const auto val = llvm::ConstantInt::get(ty, 0);
  SimpleGetValue(sm, proto, meta, ctx, ty, val);
}

auto spp::codegen::fn_impls::StdNumIntOne(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  const auto val = llvm::ConstantInt::get(ty, 1);
  SimpleGetValue(sm, proto, meta, ctx, ty, val);
}

auto spp::codegen::fn_impls::StdNumIntTwo(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  const auto val = llvm::ConstantInt::get(ty, 2);
  SimpleGetValue(sm, proto, meta, ctx, ty, val);
}

auto spp::codegen::fn_impls::StdIntrinsicsMinVal(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  // The lowest representable value for this sized-integer type. LLVM integer types carry no sign, so signedness is
  // read off the resolved "Self" return type's name ("S32" vs "U32") instead of "ty".
  const auto is_signed = analyse::utils::type_predicates::IsTypeSignedInteger(
    *proto->ReturnType, *sm->CurrentScope);
  const auto bit_width = ty->getIntegerBitWidth();
  const auto val = llvm::ConstantInt::get(
    ty, is_signed ? llvm::APInt::getSignedMinValue(bit_width) : llvm::APInt::getMinValue(bit_width));
  SimpleGetValue(sm, proto, meta, ctx, ty, val);
}

auto spp::codegen::fn_impls::StdIntrinsicsMaxVal(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  // The highest representable value for this sized-integer type. See StdIntrinsicsMinVal for why signedness
  // comes from the return type's name rather than "ty".
  const auto is_signed = analyse::utils::type_predicates::IsTypeSignedInteger(
    *proto->ReturnType, *sm->CurrentScope);
  const auto bit_width = ty->getIntegerBitWidth();
  const auto val = llvm::ConstantInt::get(
    ty, is_signed ? llvm::APInt::getSignedMaxValue(bit_width) : llvm::APInt::getMaxValue(bit_width));
  SimpleGetValue(sm, proto, meta, ctx, ty, val);
}

auto spp::codegen::fn_impls::StdIntrinsicsFminVal(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  // Most negative finite value representable by this float type.
  const auto val = llvm::ConstantFP::get(*ctx->Context, llvm::APFloat::getLargest(ty->getFltSemantics(), true));
  SimpleGetValue(sm, proto, meta, ctx, ty, val);
}

auto spp::codegen::fn_impls::StdIntrinsicsFmaxVal(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  // Largest finite value representable by this float type.
  const auto val = llvm::ConstantFP::get(*ctx->Context, llvm::APFloat::getLargest(ty->getFltSemantics(), false));
  SimpleGetValue(sm, proto, meta, ctx, ty, val);
}

// =========================================================================================================
// Layer 3: two-operand intrinsics with a shape of their own (the saturating shifts)
// =========================================================================================================

auto spp::codegen::fn_impls::StdIntrinsicsSshlSaturating(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{ty, ty});
  ctx->Builder.CreateRet(EmitSaturatingShift(ctx, true, fn->arg_begin(), fn->arg_begin() + 1));
}

auto spp::codegen::fn_impls::StdIntrinsicsUshlSaturating(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{ty, ty});
  ctx->Builder.CreateRet(EmitSaturatingShift(ctx, false, fn->arg_begin(), fn->arg_begin() + 1));
}

// =========================================================================================================
// Layer 3: one-operand intrinsics with a shape of their own ("bswap", the debug breakpoint)
// =========================================================================================================

auto spp::codegen::fn_impls::StdIntrinsicsBswap(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  // "(value: T) -> T". "llvm.bswap" only takes a whole number of byte pairs; a one-byte value is its own swap, so it
  // is returned as it is.
  const auto uid = "." + utils::Uid();
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{ty});
  const auto width = ty->getIntegerBitWidth();
  if (width == 8) {
    ctx->Builder.CreateRet(fn->arg_begin());
    return;
  }
  if (width % 16 != 0) { Ice(std::format("bswap of a {}-bit integer: not a whole number of byte pairs", width)); }

  const auto intrinsic_fn = llvm::Intrinsic::getOrInsertDeclaration(ctx->Module.get(), llvm::Intrinsic::bswap, {ty});
  ctx->Builder.CreateRet(ctx->Builder.CreateCall(intrinsic_fn, {fn->arg_begin()}, "intrinsic.result" + uid));
}

auto spp::codegen::fn_impls::StdDebugBreakpointInternal(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  SimpleCreateFn(sm, proto, meta, ctx, ty, {});
  ctx->Builder.CreateIntrinsic(llvm::Intrinsic::debugtrap, {}, {}, {}, "");
  ctx->Builder.CreateRetVoid();
}

// =========================================================================================================
// Layer 3: three-way integer comparisons. "(this: &T, that: &T) -> S32": "ty" (per the dispatcher) is the return
// type "S32" - "T" is read off "this" instead. "llvm.scmp"/"llvm.ucmp" are overloaded on both the result type and
// the operand type, so both types are passed to "getOrInsertDeclaration".
// =========================================================================================================

auto spp::codegen::fn_impls::StdIntrinsicsScmp(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  // Both operands are declared "&T", so they arrive as pointers and the values have to be read out of them before
  // the comparison intrinsic - which takes the integers themselves - can be handed anything.
  const auto this_param = proto->FnParamGroup->GetAllParams()[0];
  const auto operand_ty = GetLlvmTypeOf(
    TypeRef::Of(*this_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);

  const auto uid = "." + utils::Uid();
  const auto ptr_ty = llvm::cast<llvm::Type>(llvm::PointerType::get(*ctx->Context, 0));
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{ptr_ty, ptr_ty});
  const auto lhs = ctx->Builder.CreateLoad(operand_ty, fn->arg_begin(), "intrinsic.lhs" + uid);
  const auto rhs = ctx->Builder.CreateLoad(operand_ty, fn->arg_begin() + 1, "intrinsic.rhs" + uid);
  const auto intrinsic_fn = llvm::Intrinsic::getOrInsertDeclaration(
    ctx->Module.get(), llvm::Intrinsic::scmp, {ty, operand_ty});
  const auto result = ctx->Builder.CreateCall(intrinsic_fn, {lhs, rhs}, "intrinsic.result" + uid);
  ctx->Builder.CreateRet(result);
}

auto spp::codegen::fn_impls::StdIntrinsicsUcmp(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  // Both operands are declared "&T", so they arrive as pointers and the values have to be read out of them before
  // the comparison intrinsic - which takes the integers themselves - can be handed anything.
  const auto this_param = proto->FnParamGroup->GetAllParams()[0];
  const auto operand_ty = GetLlvmTypeOf(
    TypeRef::Of(*this_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);

  const auto uid = "." + utils::Uid();
  const auto ptr_ty = llvm::cast<llvm::Type>(llvm::PointerType::get(*ctx->Context, 0));
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{ptr_ty, ptr_ty});
  const auto lhs = ctx->Builder.CreateLoad(operand_ty, fn->arg_begin(), "intrinsic.lhs" + uid);
  const auto rhs = ctx->Builder.CreateLoad(operand_ty, fn->arg_begin() + 1, "intrinsic.rhs" + uid);
  const auto intrinsic_fn = llvm::Intrinsic::getOrInsertDeclaration(
    ctx->Module.get(), llvm::Intrinsic::ucmp, {ty, operand_ty});
  const auto result = ctx->Builder.CreateCall(intrinsic_fn, {lhs, rhs}, "intrinsic.result" + uid);
  ctx->Builder.CreateRet(result);
}

// =========================================================================================================
// Layer 3: bespoke - "fpclass" needs two different argument types plus a Bool return, so it can't go through
// "SimpleBinaryIntrinsicCall" (which assumes both operands and the result share type "ty").
// =========================================================================================================

auto spp::codegen::fn_impls::StdIntrinsicsFpclass(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty)
  -> void {
  // "(value: T, flag: S32) -> Bool"; "ty" (per the dispatcher) is the return type "Bool" (i1) - "T" is read off the
  // "value" parameter instead.
  const auto value_param = proto->FnParamGroup->GetNonSelfParams()[0];
  const auto value_ty = GetLlvmTypeOf(
    TypeRef::Of(*value_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);

  const auto uid = "." + utils::Uid();
  const auto i32_ty = llvm::cast<llvm::Type>(llvm::Type::getInt32Ty(*ctx->Context));
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{value_ty, i32_ty});
  const auto value_arg = fn->arg_begin();
  const auto flag_arg = fn->arg_begin() + 1;
  const auto intrinsic_fn = llvm::Intrinsic::getOrInsertDeclaration(
    ctx->Module.get(), llvm::Intrinsic::is_fpclass, {value_ty});

  static constexpr auto kClassCount = 10u;
  const auto done_bb = llvm::BasicBlock::Create(*ctx->Context, "fpclass.done" + uid, fn);
  const auto other_bb = llvm::BasicBlock::Create(*ctx->Context, "fpclass.other" + uid, fn);
  const auto sw = ctx->Builder.CreateSwitch(flag_arg, other_bb, kClassCount);

  auto incoming = Vec<Pair<llvm::Value*, llvm::BasicBlock*>>();
  for (auto i = 0u; i < kClassCount; ++i) {
    const auto case_bb = llvm::BasicBlock::Create(*ctx->Context, "fpclass.c" + std::to_string(i) + uid, fn);
    sw->addCase(llvm::cast<llvm::ConstantInt>(llvm::ConstantInt::get(i32_ty, i)), case_bb);
    ctx->Builder.SetInsertPoint(case_bb);
    const auto hit = ctx->Builder.CreateCall(
      intrinsic_fn, {value_arg, llvm::ConstantInt::get(i32_ty, 1u << i)}, "intrinsic.result" + uid);
    ctx->Builder.CreateBr(done_bb);
    incoming.emplace_back(hit, case_bb);
  }

  ctx->Builder.SetInsertPoint(other_bb);
  ctx->Builder.CreateBr(done_bb);

  ctx->Builder.SetInsertPoint(done_bb);
  const auto result = ctx->Builder.CreatePHI(ty, kClassCount + 1, "intrinsic.result" + uid);
  for (auto const &[val, bb] : incoming) { result->addIncoming(val, bb); }
  result->addIncoming(llvm::ConstantInt::get(ty, 0), other_bb);
  ctx->Builder.CreateRet(result);
}

// =========================================================================================================
// Layer 3: bespoke - coroutines / arrays / vectors / slots / futures / memory / atomics.
// =========================================================================================================

auto spp::codegen::fn_impls::StdGeneratorSend(
  SPP_LLVM_FUNC_INFO,
  LlvmCtx *ctx,
  llvm::Type *)
  -> void {
  // Dummy function for analysis. Still needs terminating. The ".res()" operator handles the lowering for generators
  // there, so reaching this body means "send" was called directly rather than through it.
  EmitCheckFailed(ctx, RuntimeCheck::GeneratorSend);
}

auto spp::codegen::fn_impls::StdGeneratorOnceSend(
  SPP_LLVM_FUNC_INFO,
  LlvmCtx *ctx,
  llvm::Type *)
  -> void {
  // Dummy function for analysis. Still needs terminating. The ".res()" operator handles the lowering for generators
  // there, so reaching this body means "send" was called directly rather than through it.
  EmitCheckFailed(ctx, RuntimeCheck::GeneratorSend);
}

auto spp::codegen::fn_impls::StdGeneratorDrop(
  SPP_LLVM_FUNC_INFO,
  LlvmCtx *ctx,
  llvm::Type *)
  -> void {
  //

  // A generator is a bare coroutine handle, and destroying one means destroying the frame it refers to - nothing else
  // frees that frame. "self" is taken by move, so its slot holds the handle itself, and that slot is the address the
  // destruction works through. "EmitDrop" is what knows to lower a generator to "llvm.coro.destroy", including the
  // null check for a handle that was never assigned one.
  const auto self_param = proto->FnParamGroup->GetSelfParam();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(self_param->ExtractName().get());
  const auto self_ty_ref = self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  EmitDrop(self_ty_ref, self_sym->LlvmInfo->Alloca, sm, meta, ctx);
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdCffiCClosureFrom(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // A closure and a "CClosure" are the same two pointers in the same order - the function and the environment it
  // captures - so this reads the pair back out under the other name. Nothing is copied, and nothing can be: the
  // environment's size is not in the closure's type, which is why it is heap allocated where it is built.
  const auto uid = "." + utils::Uid();
  const auto value_param = proto->FnParamGroup->GetNonSelfParams()[0];
  const auto value_sym = sm->CurrentScope->FindVarSymbol(value_param->ExtractName().get());

  // Both sides are two pointers, but they are different named struct types, and llvm holds a return to the exact one
  // the function declares - so the fields are read out of the closure and put back into "CClosure"'s own type.
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto pair_ty = llvm::StructType::get(*ctx->Context, {ptr_ty, ptr_ty});
  const auto pair = ctx->Builder.CreateLoad(pair_ty, value_sym->LlvmInfo->Alloca, "c_closure.from.pair" + uid);

  const auto ret_ty = ctx->Builder.GetInsertBlock()->getParent()->getReturnType();
  auto out = llvm::cast<llvm::Value>(llvm::PoisonValue::get(ret_ty));
  out = ctx->Builder.CreateInsertValue(
    out, ctx->Builder.CreateExtractValue(pair, {0}, "c_closure.from.fn" + uid), {0});
  out = ctx->Builder.CreateInsertValue(
    out, ctx->Builder.CreateExtractValue(pair, {1}, "c_closure.from.env" + uid), {1});
  ctx->Builder.CreateRet(out);
}

auto spp::codegen::fn_impls::StdFunctionFunMovDrop(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // A closure that captures anything it can carry away holds its environment on the heap, because it may outlive the
  // frame that made it (see "ClosureExpressionAst::Stage11_CodeGen"). Dropping the closure is what releases it: the
  // environment's own header holds what drops the captures it owns, and says whether there is storage to free
  // ("EmitDropClosureEnv"), because a "FunRef" dropped as a "FunMov" has its environment on a stack. Every closure of
  // one signature has this type, so the destructor is read from the header, not from the type. The value is the
  // "{fn, env}" pair, so the environment is the second field.
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto pair_ty = llvm::StructType::get(*ctx->Context, {ptr_ty, ptr_ty});

  const auto pair = ctx->Builder.CreateLoad(pair_ty, self_sym->LlvmInfo->Alloca, "fun_mov.drop.pair" + uid);
  const auto env = ctx->Builder.CreateExtractValue(pair, {1}, "fun_mov.drop.env" + uid);
  EmitDropClosureEnv(env, ctx);
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdNonNullRead(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  //
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto data_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "non_null.read.data_ptr" + uid);

  // Add a Void guard to cover all eventualities of the generic
  // instantiation of intrinsic functions. Use the special return
  // void instruction in this case.
  if (IsValuelessType(ty)) {
    ctx->Builder.CreateRetVoid();
    return;
  }

  const auto val = ctx->Builder.CreateLoad(ty, data_ptr, "non_null.read.val" + uid);
  ctx->Builder.CreateRet(val);
}

auto spp::codegen::fn_impls::StdNonNullWrite(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  //
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "non_null.write.self");
  const auto data_ptr = ctx->Builder.CreateLoad(ptr_ty, self_ptr, "non_null.write.data_ptr");

  // Add a Void guard to cover all eventualities of the generic
  // instantiation of intrinsic functions. In this case, a Void
  // generic arg means the param is removed from the signature.
  // Use the special return void instruction in this case.
  const auto value_params = proto->FnParamGroup->GetNonSelfParams();
  if (value_params.empty()) {
    ctx->Builder.CreateRetVoid();
    return;
  }

  const auto value_param = value_params[0];
  const auto value_sym = sm->CurrentScope->FindVarSymbol(value_param->ExtractName().get());
  const auto value_ty = GetLlvmTypeOf(
    TypeRef::Of(*value_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);
  const auto value_val = ctx->Builder.CreateLoad(value_ty, value_sym->LlvmInfo->Alloca, "non_null.write.value");

  ctx->Builder.CreateStore(value_val, data_ptr);
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdNonNullRaw(
  SPP_LLVM_FUNC_INFO,
  LlvmCtx *ctx,
  llvm::Type *)
  -> void {
  //
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "non_null.raw.self");
  const auto data_ptr = ctx->Builder.CreateLoad(ptr_ty, self_ptr, "non_null.raw.data_ptr");

  // "Ptr" and "NonNull" are both pointers: the same bits.
  ctx->Builder.CreateRet(data_ptr);
}

auto spp::codegen::fn_impls::StdNonNullEraseType(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "non_null.erase_type.self");
  ctx->Builder.CreateRet(self_ptr);
}

auto spp::codegen::fn_impls::StdNonNullCast(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  //
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "non_null.cast.self");
  ctx->Builder.CreateRet(self_ptr);
}

auto spp::codegen::fn_impls::SimpleNonNullOffsetBytes(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *, const bool backwards) -> void {
  // "self" by value: its slot holds the address. The offset stays inside the allocation (std moves between a block's
  // header and its value), so the step is "inbounds" and the result non-null.
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "non_null.offset_bytes.self");
  const auto n_param = proto->FnParamGroup->GetNonSelfParams()[0];
  auto n = MemOpsValue(sm, *n_param, TargetSizeType(*ctx->Context), ctx, "non_null.offset_bytes.n");
  if (backwards) { n = ctx->Builder.CreateNeg(n, "non_null.offset_bytes.neg"); }
  ctx->Builder.CreateRet(ctx->Builder.CreateInBoundsGEP(
    llvm::Type::getInt8Ty(*ctx->Context), self_ptr, n, "non_null.offset_bytes"));
}

auto spp::codegen::fn_impls::SimpleNonNullPointeeLayout(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, const bool align) -> void {
  // A static "T" is measured where it is known. A "dyn" one is read off the vtable's header: "&self" holds the address
  // of the "{data, vtable}" pair.
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto t_ref = TypeRef::Of(*TypeIdentifierAst::FromString("T"), *sm->CurrentScope);
  if (not analyse::utils::type_predicates::IsTypeDyn(t_ref, *sm->CurrentScope)) {
    ctx->Builder.CreateRet(llvm::ConstantInt::get(ty, align ? AlignOf(*sm, t_ref) : SizeOf(*sm, t_ref)));
    return;
  }
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "non_null.pointee.self");
  const auto pair = ctx->Builder.CreateLoad(DynBorrowType(ctx), self_ptr, "non_null.pointee.pair");
  using analyse::utils::dyn_dispatch::kVtableAlignSlot;
  using analyse::utils::dyn_dispatch::kVtableSizeSlot;
  ctx->Builder.CreateRet(
    LoadVtableSlot(pair, align ? kVtableAlignSlot : kVtableSizeSlot, ty, "non_null.pointee.layout", ctx));
}

auto spp::codegen::fn_impls::StdNonNullDropPointee(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // "self" by value: its slot holds the pointer, or for a "dyn" type the "{data, vtable}" pair, whose vtable's first
  // slot is the helper destroying a value of the real type in place.
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto t_ref = TypeRef::Of(*TypeIdentifierAst::FromString("T"), *sm->CurrentScope);
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  if (not analyse::utils::type_predicates::IsTypeDyn(t_ref, *sm->CurrentScope)) {
    const auto ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "non_null.drop_pointee.ptr");
    EmitDrop(t_ref, ptr, sm, meta, ctx);
    ctx->Builder.CreateRetVoid();
    return;
  }
  const auto pair = ctx->Builder.CreateLoad(DynBorrowType(ctx), self_sym->LlvmInfo->Alloca, "non_null.drop_pointee.pair");
  const auto data = ctx->Builder.CreateExtractValue(pair, {0}, "non_null.drop_pointee.data");
  const auto drop_fn = LoadVtableSlot(
    pair, analyse::utils::dyn_dispatch::kVtableDropSlot, ptr_ty, "non_null.drop_pointee.fn", ctx);
  const auto drop_ty = llvm::FunctionType::get(llvm::Type::getVoidTy(*ctx->Context), {ptr_ty}, false);
  ctx->Builder.CreateCall(drop_ty, drop_fn, {data}, CfiDynCallBundles(kDynDropSignature, ctx));
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdNonNullFromPtrInner(
  SPP_LLVM_FUNC_INFO,
  LlvmCtx *ctx,
  llvm::Type *)
  -> void {
  // A "Ptr" is the same bits as a "NonNull" ("from_ptr" checked it
  // is not null).
  const auto ptr_param = proto->FnParamGroup->GetAllParams()[0];
  const auto ptr_sym = sm->CurrentScope->FindVarSymbol(ptr_param->ExtractName().get());
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  ctx->Builder.CreateRet(ctx->Builder.CreateLoad(ptr_ty, ptr_sym->LlvmInfo->Alloca, "non_null.from_ptr.ptr"));
}

auto spp::codegen::fn_impls::StdNonNullDangling(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  // "T"'s alignment as an address: a non-zero power of two, so
  // non-null and aligned, and never one of an allocation. Made
  // from nothing the caller passes, so no address can be forged.
  const auto t_ast = TypeIdentifierAst::FromString("T");
  const auto align = AlignOf(*sm, TypeRef::Of(*t_ast, *sm->CurrentScope));
  const auto size_ty = TargetSizeType(*ctx->Context);
  ctx->Builder.CreateRet(ctx->Builder.CreateIntToPtr(llvm::ConstantInt::get(size_ty, align), ty, "non_null.dangling"));
}

auto spp::codegen::fn_impls::StdPtrNull(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  // The null pointer, from nothing the caller passes.
  ctx->Builder.CreateRet(llvm::ConstantPointerNull::get(llvm::cast<llvm::PointerType>(ty)));
}

auto spp::codegen::fn_impls::StdPtrIsNull(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // "&self": the borrow, then the pointer it borrows.
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "ptr.is_null.self");
  const auto value = ctx->Builder.CreateLoad(ptr_ty, self_ptr, "ptr.is_null.value");
  ctx->Builder.CreateRet(ctx->Builder.CreateIsNull(value, "ptr.is_null"));
}

auto spp::codegen::fn_impls::StdPtrAddr(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  // Read only: the address, as a "USize". Nothing makes a pointer
  // from one.
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "ptr.addr.self");
  const auto value = ctx->Builder.CreateLoad(ptr_ty, self_ptr, "ptr.addr.value");
  ctx->Builder.CreateRet(ctx->Builder.CreatePtrToInt(value, ty, "ptr.addr"));
}

auto spp::codegen::fn_impls::StdNonNullFromMut(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // "place" is "&mut T" - a borrow, so its slot holds the address of the value, and a "NonNull[T]" lowers to that same
  // address. A Void generic arg removes the parameter; there is no address to take, and nothing can be read through it.
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto params = proto->FnParamGroup->GetAllParams();
  if (params.empty()) {
    ctx->Builder.CreateRet(llvm::PoisonValue::get(ptr_ty));
    return;
  }
  const auto place_sym = sm->CurrentScope->FindVarSymbol(params[0]->ExtractName().get());
  const auto addr = ctx->Builder.CreateLoad(ptr_ty, place_sym->LlvmInfo->Alloca, "non_null.from_mut.addr");
  ctx->Builder.CreateRet(addr);
}

auto spp::codegen::fn_impls::StdVolRead(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  //
  using asts::generate::common_types_precompiled::SELF_VAR;

  //
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(
    ptr_ty, self_sym->LlvmInfo->Alloca, "vol.read.self" + uid);
  const auto self_ty_ref = self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto self_ty = GetLlvmTypeOf(self_ty_ref, ctx);

  // Get the "value" alloca and load the value from it. The
  // field is the first field on the "self" object.
  const auto llvm_val_field = ctx->Builder.CreateStructGEP(
    self_ty, self_ptr, 0, "vol.read.val_field" + uid);

  const auto llvm_val = ctx->Builder.CreateLoad(
    ty, llvm_val_field, true, "vol.read.val" + uid);
  ctx->Builder.CreateRet(llvm_val);
}

auto spp::codegen::fn_impls::StdVolWrite(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  //
  using asts::generate::common_types_precompiled::SELF_VAR;

  //
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(
    ptr_ty, self_sym->LlvmInfo->Alloca, "vol.read.self" + uid);
  const auto self_ty_ref = self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto self_ty = GetLlvmTypeOf(self_ty_ref, ctx);

  // Get the llvm representation of the value being written
  // to this volatile value.
  const auto new_param = proto->FnParamGroup->GetNonSelfParams()[0];
  const auto new_alloca = sm->CurrentScope->FindVarSymbol(new_param->ExtractName().get(), true)->LlvmInfo->Alloca;
  const auto new_type = GetLlvmTypeOf(TypeRef::Of(*new_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);
  const auto new_val = ctx->Builder.CreateLoad(new_type, new_alloca, "vol.write.new_val" + uid);

  // Get the "value" alloca and store the value into it. The
  // field is the first field on the "self" object.
  const auto llvm_val_field = ctx->Builder.CreateStructGEP(
    self_ty, self_ptr, 0, "vol.read.val_field" + uid);

  ctx->Builder.CreateStore(new_val, llvm_val_field, true);
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdVolReplace(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "vol.replace.self" + uid);
  const auto slot_ty = llvm::cast<llvm::StructType>(
    GetLlvmTypeOf(self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention(), ctx));

  const auto val_field_ptr = ctx->Builder.CreateStructGEP(slot_ty, self_ptr, 0, "vol.replace.val_ptr" + uid);
  const auto val_ty = slot_ty->getElementType(0);

  const auto new_val_param = proto->FnParamGroup->GetNonSelfParams()[0];
  const auto new_val_sym = sm->CurrentScope->FindVarSymbol(new_val_param->ExtractName().get());
  const auto new_val_ptr = new_val_sym->LlvmInfo->Alloca;

  const auto old_val = ctx->Builder.CreateLoad(val_ty, val_field_ptr, true, "vol.replace.old" + uid);
  const auto new_val = ctx->Builder.CreateLoad(val_ty, new_val_ptr, true, "vol.replace.new" + uid);
  ctx->Builder.CreateStore(new_val, val_field_ptr, true);
  ctx->Builder.CreateRet(old_val);
}

auto spp::codegen::fn_impls::StdRawBufTakeAt(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // Bounds-checked "take", which moves the element at an index
  // off the buffer and hands it back as "Some(val)", or "None"
  // when the index is past the buffer's capacity.
  using asts::generate::common_types_precompiled::SELF_VAR;

  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto self_ty_ref = self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto self_ty_sym = self_ty_ref.Symbol;
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "raw_buf.take_at.self" + uid);

  const auto elem_ref = self_ty_sym->TypeArgRef("T");
  const auto elem_ty_sym = elem_ref.Symbol;
  const auto elem_ty = GetLlvmTypeOf(elem_ref, ctx);

  // "self" is a parameter like any other, and is reached through
  // its own symbol above, so the declared parameters are counted
  // without it.
  const auto index_param = proto->FnParamGroup->GetNonSelfParams()[0];
  const auto index_sym = sm->CurrentScope->FindVarSymbol(index_param->ExtractName().get());
  const auto usize_ty = GetLlvmTypeOf(
    TypeRef::Of(*index_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);
  const auto index_val = ctx->Builder.CreateLoad(
    usize_ty, index_sym->LlvmInfo->Alloca, "raw_buf.take_at.index" + uid);

  // The returned "Opt[T]", and the discriminants of its two
  // alternatives. They are asked for by name rather than
  // taken by position, because nothing about the variant
  // guarantees which order its members are declared in.
  const auto opt_ty_spp = proto->ReturnType->WithoutConvention();
  const auto opt_llvm_ty = GetLlvmTypeOf(TypeRef::Of(*opt_ty_spp, *sm->CurrentScope), ctx);
  const auto some_ty_spp = asts::generate::common_types::SomeType(
    proto->PosStart(), AstCloneShared(elem_ty_sym->FqName()));
  const auto none_ty_spp = asts::generate::common_types::None(proto->PosStart());
  const auto opt_ref = TypeRef::Of(*opt_ty_spp, *sm->CurrentScope);
  const auto some_tag = GetVariantIndexOfMember(
    opt_ref, TypeRef::Of(*some_ty_spp, *sm->CurrentScope), *sm->CurrentScope);
  const auto none_tag = GetVariantIndexOfMember(
    opt_ref, TypeRef::Of(*none_ty_spp, *sm->CurrentScope), *sm->CurrentScope);
  SPP_ASSERT(some_tag.has_value() and none_tag.has_value());

  const auto self_llvm_ty = llvm::cast<llvm::StructType>(GetLlvmTypeOf(self_ty_ref, ctx));
  const auto capacity_idx = GetPhysicalFieldIndex(*self_ty_sym->LlvmInfo, 1);
  const auto capacity = ctx->Builder.CreateLoad(
    usize_ty,
    ctx->Builder.CreateStructGEP(self_llvm_ty, self_ptr, capacity_idx, "raw_buf.take_at.capacity.ptr" + uid),
    "raw_buf.take_at.capacity" + uid);

  const auto fn = ctx->Builder.GetInsertBlock()->getParent();
  const auto in_bounds_bb = llvm::BasicBlock::Create(
    *ctx->Context, "raw_buf.take_at.in_bounds" + uid, fn);
  const auto out_of_bounds_bb = llvm::BasicBlock::Create(
    *ctx->Context, "raw_buf.take_at.out_of_bounds" + uid, fn);
  ctx->Builder.CreateCondBr(
    ctx->Builder.CreateICmpULT(index_val, capacity, "raw_buf.take_at.in_range" + uid),
    in_bounds_bb, out_of_bounds_bb);

  ctx->Builder.SetInsertPoint(in_bounds_bb);
  const auto data_idx = GetPhysicalFieldIndex(*self_ty_sym->LlvmInfo, 0);
  const auto buf_ptr = ctx->Builder.CreateLoad(
    ptr_ty,
    ctx->Builder.CreateStructGEP(self_llvm_ty, self_ptr, data_idx, "raw_buf.take_at.buf.ptr" + uid),
    "raw_buf.take_at.buf" + uid);
  const auto elem_val = ctx->Builder.CreateLoad(
    elem_ty,
    ctx->Builder.CreateInBoundsGEP(elem_ty, buf_ptr, index_val, "raw_buf.take_at.elem.ptr" + uid),
    "raw_buf.take_at.elem" + uid);
  ctx->Builder.CreateRet(
    BuildVariant(elem_val, opt_llvm_ty, *some_tag, "raw_buf.take_at.some" + uid, ctx));

  ctx->Builder.SetInsertPoint(out_of_bounds_bb);
  ctx->Builder.CreateRet(
    BuildVariant(nullptr, opt_llvm_ty, *none_tag, "raw_buf.take_at.none" + uid, ctx));
}

auto spp::codegen::fn_impls::StdRawBufPlaceAt(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  using asts::generate::common_types_precompiled::SELF_VAR;
  //
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto self_ty_ref = self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto self_ty_sym = self_ty_ref.Symbol;
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "vol.replace.self" + uid);

  const auto elem_ty = GetLlvmTypeOf(self_ty_sym->TypeArgRef("T"), ctx);

  // "self" is a parameter like any other, and is reached through its own symbol above, so the declared parameters
  // are counted without it.
  const auto index_param = proto->FnParamGroup->GetNonSelfParams()[0];
  const auto index_sym = sm->CurrentScope->FindVarSymbol(index_param->ExtractName().get());
  const auto usize_ty = GetLlvmTypeOf(
    TypeRef::Of(*index_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);
  const auto index_val = ctx->Builder.CreateLoad(usize_ty, index_sym->LlvmInfo->Alloca, "raw_buf.place_at.index");

  const auto element_param = proto->FnParamGroup->GetNonSelfParams()[1];
  const auto element_sym = sm->CurrentScope->FindVarSymbol(element_param->ExtractName().get());
  const auto element_val = ctx->Builder.CreateLoad(elem_ty, element_sym->LlvmInfo->Alloca, "raw_buf.place_at.element");

  const auto self_llvm_ty = llvm::cast<llvm::StructType>(GetLlvmTypeOf(self_ty_ref, ctx));
  const auto data_idx = GetPhysicalFieldIndex(*self_ty_sym->LlvmInfo, 0);
  const auto buf_ptr = ctx->Builder.CreateLoad(
    ptr_ty, ctx->Builder.CreateStructGEP(self_llvm_ty, self_ptr, data_idx, "raw_buf.place_at.buf_ptr" + uid),
    "raw_buf.place_at.buf" + uid);

  const auto elem_addr = ctx->Builder.CreateInBoundsGEP(elem_ty, buf_ptr, index_val, "raw_buf.place_at.elem_addr");
  ctx->Builder.CreateStore(element_val, elem_addr);
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdRawBufShift(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  //
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto self_ty_ref = self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto self_ty_sym = self_ty_ref.Symbol;
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "vol.replace.self" + uid);

  const auto elem_ty = GetLlvmTypeOf(self_ty_sym->TypeArgRef("T"), ctx);

  const auto from_param = proto->FnParamGroup->GetNonSelfParams()[0];
  const auto upto_param = proto->FnParamGroup->GetNonSelfParams()[1];
  const auto count_param = proto->FnParamGroup->GetNonSelfParams()[2];
  const auto from_sym = sm->CurrentScope->FindVarSymbol(from_param->ExtractName().get());
  const auto upto_sym = sm->CurrentScope->FindVarSymbol(upto_param->ExtractName().get());
  const auto count_sym = sm->CurrentScope->FindVarSymbol(count_param->ExtractName().get());
  const auto usize_ty = GetLlvmTypeOf(
    TypeRef::Of(*from_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);
  const auto from_val = ctx->Builder.CreateLoad(usize_ty, from_sym->LlvmInfo->Alloca, "raw_buf.shift.from");
  const auto upto_val = ctx->Builder.CreateLoad(usize_ty, upto_sym->LlvmInfo->Alloca, "raw_buf.shift.upto");
  const auto count_val = ctx->Builder.CreateLoad(usize_ty, count_sym->LlvmInfo->Alloca, "raw_buf.shift.count");

  const auto self_llvm_ty = llvm::cast<llvm::StructType>(GetLlvmTypeOf(self_ty_ref, ctx));
  const auto data_idx = GetPhysicalFieldIndex(*self_ty_sym->LlvmInfo, 0);
  const auto buf_ptr = ctx->Builder.CreateLoad(
    ptr_ty, ctx->Builder.CreateStructGEP(self_llvm_ty, self_ptr, data_idx, "raw_buf.shift.buf_ptr" + uid),
    "raw_buf.shift.buf" + uid);

  const auto src_addr = ctx->Builder.CreateInBoundsGEP(elem_ty, buf_ptr, from_val, "raw_buf.shift.src");
  const auto dst_addr = ctx->Builder.CreateInBoundsGEP(elem_ty, buf_ptr, upto_val, "raw_buf.shift.dst");

  auto const &dl = ctx->Module->getDataLayout();
  const auto elem_size = dl.getTypeAllocSize(elem_ty).getFixedValue();
  const auto elem_align = dl.getABITypeAlign(elem_ty);
  const auto byte_count = ctx->Builder.CreateMul(
    count_val, llvm::ConstantInt::get(usize_ty, elem_size), "raw_buf.shift.bytes");

  ctx->Builder.CreateMemMove(dst_addr, elem_align, src_addr, elem_align, byte_count);
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdRawBufClearRange(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  //
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto uid = "." + utils::Uid();
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto self_ty_ref = self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto self_ty_sym = self_ty_ref.Symbol;
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "raw_buf.clear.self" + uid);

  const auto elem_ref = self_ty_sym->TypeArgRef("T");

  // An element that owns nothing has no destructor to run,
  // so the whole loop collapses to nothing rather than to
  // a loop with an empty body.
  if (not analyse::utils::drop_utils::NeedsDrop(elem_ref, *sm, meta)) {
    ctx->Builder.CreateRetVoid();
    return;
  }

  const auto elem_ty = GetLlvmTypeOf(elem_ref, ctx);
  const auto start_param = proto->FnParamGroup->GetNonSelfParams()[0];
  const auto count_param = proto->FnParamGroup->GetNonSelfParams()[1];
  const auto start_sym = sm->CurrentScope->FindVarSymbol(start_param->ExtractName().get());
  const auto count_sym = sm->CurrentScope->FindVarSymbol(count_param->ExtractName().get());
  const auto usize_ty = GetLlvmTypeOf(
    TypeRef::Of(*start_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);
  const auto start_val = ctx->Builder.CreateLoad(usize_ty, start_sym->LlvmInfo->Alloca, "raw_buf.clear.start");
  const auto count_val = ctx->Builder.CreateLoad(usize_ty, count_sym->LlvmInfo->Alloca, "raw_buf.clear.count");

  const auto self_llvm_ty = llvm::cast<llvm::StructType>(GetLlvmTypeOf(self_ty_ref, ctx));
  const auto data_idx = GetPhysicalFieldIndex(*self_ty_sym->LlvmInfo, 0);
  const auto buf_ptr = ctx->Builder.CreateLoad(
    ptr_ty, ctx->Builder.CreateStructGEP(self_llvm_ty, self_ptr, data_idx, "raw_buf.clear.buf_ptr" + uid),
    "raw_buf.clear.buf" + uid);

  // Walk "[start, start + count)" one element at a time,
  // destroying each in place. The counter runs from zero
  // rather than from "start" so the exit test is against
  // "count" directly.
  const auto func = ctx->Builder.GetInsertBlock()->getParent();
  const auto cond_bb = llvm::BasicBlock::Create(*ctx->Context, "raw_buf.clear.cond" + uid, func);
  const auto body_bb = llvm::BasicBlock::Create(*ctx->Context, "raw_buf.clear.body" + uid, func);
  const auto done_bb = llvm::BasicBlock::Create(*ctx->Context, "raw_buf.clear.done" + uid, func);
  const auto entry_bb = ctx->Builder.GetInsertBlock();
  ctx->Builder.CreateBr(cond_bb);

  ctx->Builder.SetInsertPoint(cond_bb);
  const auto index = ctx->Builder.CreatePHI(usize_ty, 2, "raw_buf.clear.i" + uid);
  index->addIncoming(llvm::ConstantInt::get(usize_ty, 0), entry_bb);
  ctx->Builder.CreateCondBr(
    ctx->Builder.CreateICmpULT(index, count_val, "raw_buf.clear.more" + uid), body_bb, done_bb);

  ctx->Builder.SetInsertPoint(body_bb);
  const auto elem_index = ctx->Builder.CreateAdd(start_val, index, "raw_buf.clear.idx" + uid);
  const auto elem_addr = ctx->Builder.CreateInBoundsGEP(elem_ty, buf_ptr, elem_index, "raw_buf.clear.elem" + uid);
  EmitDrop(elem_ref, elem_addr, sm, meta, ctx);
  const auto next = ctx->Builder.CreateAdd(index, llvm::ConstantInt::get(usize_ty, 1), "raw_buf.clear.next" + uid);
  index->addIncoming(next, ctx->Builder.GetInsertBlock());
  ctx->Builder.CreateBr(cond_bb);

  ctx->Builder.SetInsertPoint(done_bb);
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdMemOpsSizeOf(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  //
  const auto t_ast = TypeIdentifierAst::FromString("T");
  const auto size_val = llvm::ConstantInt::get(ty, SizeOf(*sm, TypeRef::Of(*t_ast, *sm->CurrentScope)));
  ctx->Builder.CreateRet(size_val);
}

auto spp::codegen::fn_impls::StdMemOpsAlignOf(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  //
  const auto t_ast = TypeIdentifierAst::FromString("T");
  const auto align_val = llvm::ConstantInt::get(ty, AlignOf(*sm, TypeRef::Of(*t_ast, *sm->CurrentScope)));
  ctx->Builder.CreateRet(align_val);
}

auto spp::codegen::fn_impls::StdMemOpsNeedsDrop(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // Whether destroying a "T" runs any code, the same answer the drop glue is emitted from ("NeedsDrop"), so a
  // container's skipped drop loop can never disagree with the drops it skips.
  const auto t_ast = TypeIdentifierAst::FromString("T");
  const auto needs = analyse::utils::drop_utils::NeedsDrop(TypeRef::Of(*t_ast, *sm->CurrentScope), *sm, meta);
  ctx->Builder.CreateRet(llvm::ConstantInt::getBool(*ctx->Context, needs));
}

auto spp::codegen::fn_impls::StdMemOpsSizeOfVal(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  // Todo: std documents this as counting what a value owns on the heap ("vectors or strings"), but it answers as
  //  "size_of[T]()" does. What a value's heap size is (a "Vec[Str]": its buffer, or the strings' buffers too) needs a
  //  rule per type first.
  const auto value_param = proto->FnParamGroup->GetAllParams()[0];
  const auto value_sym = sm->CurrentScope->FindVarSymbol(value_param->ExtractName().get());
  const auto elem_ref = value_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto size_val = llvm::ConstantInt::get(ty, SizeOf(*sm, elem_ref));
  ctx->Builder.CreateRet(size_val);
}

auto spp::codegen::fn_impls::StdMemOpsAlignOfVal(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  // A value is aligned as its type: S++ has no dynamically
  // sized types, and what a value owns on the heap has no
  // bearing on the alignment of the value itself.
  const auto value_param = proto->FnParamGroup->GetAllParams()[0];
  const auto value_sym = sm->CurrentScope->FindVarSymbol(value_param->ExtractName().get());
  const auto elem_ref = value_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto align_val = llvm::ConstantInt::get(ty, AlignOf(*sm, elem_ref));
  ctx->Builder.CreateRet(align_val);
}

auto spp::codegen::fn_impls::StdMemOpsReplace(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  // "dest" is "&mut T" - a borrow, so its slot holds an address that must be loaded before use. "src" is a plain
  // by-value "T", so its own slot already holds it directly.
  const auto dest_param = proto->FnParamGroup->GetAllParams()[0];
  const auto dest_sym = sm->CurrentScope->FindVarSymbol(dest_param->ExtractName().get());
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto dest_ptr = ctx->Builder.CreateLoad(ptr_ty, dest_sym->LlvmInfo->Alloca, "mem.replace.dest_ptr");

  const auto src_param = proto->FnParamGroup->GetAllParams()[1];
  const auto src_sym = sm->CurrentScope->FindVarSymbol(src_param->ExtractName().get());

  const auto old_val = ctx->Builder.CreateLoad(ty, dest_ptr, "mem.replace.old");
  const auto new_val = ctx->Builder.CreateLoad(ty, src_sym->LlvmInfo->Alloca, "mem.replace.new");
  ctx->Builder.CreateStore(new_val, dest_ptr);
  ctx->Builder.CreateRet(old_val);
}

auto spp::codegen::fn_impls::StdMemOpsTransmute(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  // "a" is a by-value "A", so its slot holds it directly; the same bytes are reloaded as a "B". Nothing is dropped: "a"
  // was moved in, and its bytes leave as the result. Only std calls this ("!package"), so a size mismatch is a std bug.
  const auto a_param = proto->FnParamGroup->GetAllParams()[0];
  const auto a_sym = sm->CurrentScope->FindVarSymbol(a_param->ExtractName().get());
  const auto a_ref = a_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention();
  const auto b_ref = TypeRef::Of(*TypeIdentifierAst::FromString("B"), *sm->CurrentScope);
  const auto a_size = SizeOf(*sm, a_ref);
  const auto b_size = SizeOf(*sm, b_ref);
  if (a_size != b_size) {
    spp::Ice(std::format("transmute between types of different sizes: {} and {} bytes", a_size, b_size));
  }

  // The slot is aligned for "A"; read at the lesser of the two alignments.
  const auto align = llvm::Align(std::min(AlignOf(*sm, a_ref), AlignOf(*sm, b_ref)));
  const auto val = ctx->Builder.CreateAlignedLoad(ty, a_sym->LlvmInfo->Alloca, align, "mem.transmute");
  ctx->Builder.CreateRet(val);
}

auto spp::codegen::fn_impls::StdMemOpsSwap(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // "a" and "b" are both "&mut T", so each slot holds an address. Both values are read before either is written, so
  // the exchange needs no third value: no default is made to stand in, and nothing is dropped. The type handed in is
  // the return type's, "Void" here, so "T" is read off the parameter.
  const auto params = proto->FnParamGroup->GetAllParams();
  const auto a_sym = sm->CurrentScope->FindVarSymbol(params[0]->ExtractName().get());
  const auto ty = GetLlvmTypeOf(a_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention(), ctx);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto ptr_of = [&](auto const &param, const StrView name) {
    const auto sym = sm->CurrentScope->FindVarSymbol(param->ExtractName().get());
    return ctx->Builder.CreateLoad(ptr_ty, sym->LlvmInfo->Alloca, name);
  };
  const auto a_ptr = ptr_of(params[0], "mem.swap.a_ptr");
  const auto b_ptr = ptr_of(params[1], "mem.swap.b_ptr");
  const auto a_val = ctx->Builder.CreateLoad(ty, a_ptr, "mem.swap.a");
  const auto b_val = ctx->Builder.CreateLoad(ty, b_ptr, "mem.swap.b");
  ctx->Builder.CreateStore(b_val, a_ptr);
  ctx->Builder.CreateStore(a_val, b_ptr);
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdMemOpsMemCopy(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // "mem_copy(dest, src, n, dest_index, src_index)": LLVM's own
  // "memcpy", so the optimiser sees the copy (a small one becomes a
  // load and a store; a fresh allocation's contents are tracked
  // through it) where a call into sppc was opaque. The regions must
  // not overlap, as for C's "memcpy".
  const auto params = proto->FnParamGroup->GetAllParams();
  const auto size_ty = TargetSizeType(*ctx->Context);
  const auto n = MemOpsValue(sm, *params[2], size_ty, ctx, "mem.copy.n");
  const auto dest_at = MemOpsValue(sm, *params[3], size_ty, ctx, "mem.copy.dest_index");
  const auto src_at = MemOpsValue(sm, *params[4], size_ty, ctx, "mem.copy.src_index");
  const auto dest = MemOpsAddress(sm, *params[0], dest_at, ctx, "mem.copy.dest");
  const auto src = MemOpsAddress(sm, *params[1], src_at, ctx, "mem.copy.src");
  ctx->Builder.CreateMemCpy(dest, llvm::MaybeAlign(1), src, llvm::MaybeAlign(1), n);
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdMemOpsMemSet(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // "mem_set(dest, value, n, dest_index)": LLVM's own "memset", for
  // the same reason as "mem_copy".
  const auto params = proto->FnParamGroup->GetAllParams();
  const auto size_ty = TargetSizeType(*ctx->Context);
  const auto value = MemOpsValue(sm, *params[1], llvm::Type::getInt8Ty(*ctx->Context), ctx, "mem.set.value");
  const auto n = MemOpsValue(sm, *params[2], size_ty, ctx, "mem.set.n");
  const auto dest_at = MemOpsValue(sm, *params[3], size_ty, ctx, "mem.set.dest_index");
  const auto dest = MemOpsAddress(sm, *params[0], dest_at, ctx, "mem.set.dest");
  ctx->Builder.CreateMemSet(dest, value, n, llvm::MaybeAlign(1));
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdIntrinsicsLoadUnaligned(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  // "load_unaligned[T](src, index)": the "T" whose bytes start "index" bytes into "src", in the target's byte order,
  // at no alignment (one "mov" on x86-64 and aarch64; byte loads where unaligned access is not allowed).
  const auto params = proto->FnParamGroup->GetAllParams();
  const auto at = MemOpsValue(sm, *params[1], TargetSizeType(*ctx->Context), ctx, "load.unaligned.index");
  const auto src = MemOpsAddress(sm, *params[0], at, ctx, "load.unaligned.src");
  ctx->Builder.CreateRet(ctx->Builder.CreateAlignedLoad(ty, src, llvm::MaybeAlign(1), "load.unaligned"));
}

auto spp::codegen::fn_impls::StdIntrinsicsStoreUnaligned(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // "store_unaligned[T](dest, value, index)": "load_unaligned"'s inverse.
  const auto params = proto->FnParamGroup->GetAllParams();
  const auto value_ty = GetLlvmTypeOf(TypeRef::Of(*params[1]->Type, *sm->CurrentScope).WithoutConvention(), ctx);
  const auto value = MemOpsValue(sm, *params[1], value_ty, ctx, "store.unaligned.value");
  const auto at = MemOpsValue(sm, *params[2], TargetSizeType(*ctx->Context), ctx, "store.unaligned.index");
  const auto dest = MemOpsAddress(sm, *params[0], at, ctx, "store.unaligned.dest");
  ctx->Builder.CreateAlignedStore(value, dest, llvm::MaybeAlign(1));
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdMemOpsDrop(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // "val" is taken by move, so its slot holds the value itself rather than an address of one elsewhere, and that slot
  // is what the destruction works through. The value is consumed by being passed in, so nothing is left behind in the
  // caller for the destroyed storage to be read back out of.
  // A Void generic arg removes the parameter from the signature, and a Void has nothing to destroy.
  const auto params = proto->FnParamGroup->GetAllParams();
  if (params.empty()) {
    ctx->Builder.CreateRetVoid();
    return;
  }
  const auto val_param = params[0];
  const auto val_sym = sm->CurrentScope->FindVarSymbol(val_param->ExtractName().get());
  EmitDrop(val_sym->TypeRefIn(*sm->CurrentScope), val_sym->LlvmInfo->Alloca, sm, meta, ctx);
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdHintsBlackBox(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  // An empty asm that takes an address and clobbers memory: llvm must assume the asm read and rewrote what is there.
  // Being an instruction, not a call, it survives the wrapper being inlined. The owned form hides "value"'s own slot
  // and reloads the value from it; the borrowed form ("&T -> Void") hides the referent, whose address the slot holds.
  // A Void generic arg removes the parameter, leaving nothing to hide.
  const auto params = proto->FnParamGroup->GetAllParams();
  if (params.empty()) {
    ctx->Builder.CreateRetVoid();
    return;
  }
  const auto value_sym = sm->CurrentScope->FindVarSymbol(params[0]->ExtractName().get());
  const auto slot = value_sym->LlvmInfo->Alloca;
  const auto borrowed = value_sym->TypeRefIn(*sm->CurrentScope).IsBorrowed();
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto hidden = borrowed
    ? static_cast<llvm::Value*>(ctx->Builder.CreateLoad(ptr_ty, slot, "hint.black_box.ref"))
    : static_cast<llvm::Value*>(slot);
  const auto void_ty = llvm::Type::getVoidTy(*ctx->Context);
  const auto asm_ty = llvm::FunctionType::get(void_ty, {hidden->getType()}, false);
  const auto barrier = llvm::InlineAsm::get(asm_ty, "", "r,~{memory}", true);
  ctx->Builder.CreateCall(asm_ty, barrier, {hidden});
  if (borrowed) {
    ctx->Builder.CreateRetVoid();
    return;
  }
  ctx->Builder.CreateRet(ctx->Builder.CreateLoad(ty, slot, "hint.black_box"));
}

auto spp::codegen::fn_impls::StdHintsBranch(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  // "likely"/"unlikely" are lowered at the call site ("StdHintsExpect"). This wrapper is reached only by a call that
  // cannot be (an indirect one), and passes the condition through with no hint: an "llvm.expect" here would be lowered
  // before the wrapper is inlined, with no branch next to it to annotate.
  const auto param = proto->FnParamGroup->GetAllParams()[0];
  const auto slot = sm->CurrentScope->FindVarSymbol(param->ExtractName().get())->LlvmInfo->Alloca;
  ctx->Builder.CreateRet(ctx->Builder.CreateLoad(ty, slot, "hint.branch"));
}

auto spp::codegen::fn_impls::StdHintsExpect(
  Vec<llvm::Value*> const &args, LlvmCtx *ctx, const bool expected) -> llvm::Value* {
  // The "expect" is the value the caller branches on, so "LowerExpectIntrinsic" (which runs before inlining and SROA)
  // finds it as the branch's condition and weights the branch. Kept anywhere in between, such as in a variable, it is
  // lost.
  const auto cond = args[0];
  return ctx->Builder.CreateIntrinsic(
    llvm::Intrinsic::expect, {cond->getType()}, {cond, ctx->Builder.getInt1(expected)}, {}, "hint.expect");
}

auto spp::codegen::fn_impls::StdHintsColdPath(
  analyse::scopes::ScopeManager *, asts::FunctionPrototypeAst const *, asts::meta::CompilerMetaData *,
  LlvmCtx *ctx, llvm::Type *) -> void {
  // "cold_path" is lowered at the call site ("StdHintsColdPathMarker"). This wrapper is reached only by an indirect
  // call, whose block is the wrapper's own, so there is no caller's branch to hint.
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdHintsColdPathMarker(
  Vec<llvm::Value*> const &, LlvmCtx *ctx) -> llvm::Value* {
  // A call to a bodiless declaration, left in the caller's block for "ApplyColdPathHints" (llvm_pipeline) to find
  // and remove.
  const auto void_ty = llvm::Type::getVoidTy(*ctx->Context);
  auto marker = ctx->Module->getOrInsertFunction(
    kColdPathMarker, llvm::FunctionType::get(void_ty, false));
  if (const auto fn = llvm::dyn_cast<llvm::Function>(marker.getCallee())) {
    fn->setDoesNotThrow();
  }
  return ctx->Builder.CreateCall(marker);
}

auto spp::codegen::fn_impls::StdThreadingAtomicIsLockFree(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  //

  using asts::generate::common_types_precompiled::SELF_TYPE;
  const auto self_type_ref = TypeRef::Of(*SELF_TYPE, *sm->CurrentScope).WithoutConvention();
  const auto atom_ty = llvm::cast<llvm::StructType>(GetLlvmTypeOf(self_type_ref, ctx));
  const auto val_ty = atom_ty->getElementType(0);

  //
  auto const &dl = ctx->Module->getDataLayout();
  const auto max_atomic_bits = dl.getLargestLegalIntTypeSizeInBits();
  const auto is_lock_free = val_ty->getIntegerBitWidth() <= max_atomic_bits;
  const auto bool_ty = llvm::Type::getInt1Ty(*ctx->Context);
  const auto val = llvm::ConstantInt::getBool(*ctx->Context, is_lock_free);
  SimpleGetValue(sm, proto, meta, ctx, bool_ty, val);
}

auto spp::codegen::fn_impls::StdThreadingAtomicFenceInner(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  // Create the fence function.
  const auto void_ty = llvm::Type::getVoidTy(*ctx->Context);
  SimpleCreateFn(sm, proto, meta, ctx, void_ty, Vec<llvm::Type*>{});

  // Build the function body.
  ctx->Builder.CreateFence(AtomicOrderingOf(sm, "order"));
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdThreadingAtomicLoadInner(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  //
  const auto uid = "." + utils::Uid();
  const auto ptr_ty = llvm::cast<llvm::Type>(llvm::PointerType::get(*ctx->Context, 0));
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, ty, Vec{ptr_ty});

  const auto ptr_arg = fn->arg_begin();

  const auto load_inst = ctx->Builder.CreateLoad(AtomicTy(ctx, ty), ptr_arg, "atomic.load" + uid);
  load_inst->setAtomic(AtomicOrderingOf(sm, "order"));
  ctx->Builder.CreateRet(FromAtomic(ctx, load_inst, ty));
}

auto spp::codegen::fn_impls::StdThreadingAtomicStoreInner(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  //
  const auto val_param = proto->FnParamGroup->GetAllParams()[1];
  const auto val_ty = GetLlvmTypeOf(
    TypeRef::Of(*val_param->Type, *sm->CurrentScope).WithoutConvention(), ctx);

  const auto void_ty = llvm::Type::getVoidTy(*ctx->Context);
  const auto ptr_ty = llvm::cast<llvm::Type>(llvm::PointerType::get(*ctx->Context, 0));
  const auto fn = SimpleCreateFn(sm, proto, meta, ctx, void_ty, Vec{ptr_ty, val_ty});

  const auto ptr_arg = fn->arg_begin();
  const auto val_arg = fn->arg_begin() + 1;

  const auto store_inst = ctx->Builder.CreateStore(ToAtomic(ctx, val_arg, AtomicTy(ctx, val_ty)), ptr_arg);
  store_inst->setAtomic(AtomicOrderingOf(sm, "order"));
  ctx->Builder.CreateRetVoid();
}

auto spp::codegen::fn_impls::StdThreadingAtomicCompexInner(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  //
  const auto ret_ty = llvm::cast<llvm::StructType>(ty);
  const auto elem_ty = ret_ty->getElementType(0);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto fn = SimpleCreateFn(
    sm, proto, meta, ctx, ret_ty, Vec<llvm::Type*>{ptr_ty, elem_ty, elem_ty});

  const auto ptr_arg = fn->arg_begin();
  const auto old_arg = fn->arg_begin() + 1;
  const auto new_arg = fn->arg_begin() + 2;

  auto const &dl = ctx->Module->getDataLayout();
  const auto atomic_ty = AtomicTy(ctx, elem_ty);
  const auto cmpxchg_inst = ctx->Builder.CreateAtomicCmpXchg(
    ptr_arg, ToAtomic(ctx, old_arg, atomic_ty), ToAtomic(ctx, new_arg, atomic_ty), dl.getABITypeAlign(atomic_ty),
    AtomicOrderingOf(sm, "success_order"),
    AtomicOrderingOf(sm, "failure_order"));

  // Repack
  const auto uid = "." + utils::Uid();
  auto packed = llvm::cast<llvm::Value>(llvm::PoisonValue::get(ret_ty));
  packed = ctx->Builder.CreateInsertValue(
    packed, FromAtomic(ctx, ctx->Builder.CreateExtractValue(cmpxchg_inst, {0}, "compex.value" + uid), elem_ty), {0},
    "compex.packed" + uid);
  packed = ctx->Builder.CreateInsertValue(
    packed, ctx->Builder.CreateExtractValue(cmpxchg_inst, {1}, "compex.flag" + uid), {1}, "compex.packed" + uid);
  ctx->Builder.CreateRet(packed);
}

auto spp::codegen::fn_impls::StdThreadingAtomicCompexWeakInner(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void {
  //
  const auto ret_ty = llvm::cast<llvm::StructType>(ty);
  const auto elem_ty = ret_ty->getElementType(0);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto fn = SimpleCreateFn(
    sm, proto, meta, ctx, ret_ty, Vec<llvm::Type*>{ptr_ty, elem_ty, elem_ty});

  const auto ptr_arg = fn->arg_begin();
  const auto old_arg = fn->arg_begin() + 1;
  const auto new_arg = fn->arg_begin() + 2;

  auto const &dl = ctx->Module->getDataLayout();
  const auto atomic_ty = AtomicTy(ctx, elem_ty);
  const auto cmpxchg_inst = ctx->Builder.CreateAtomicCmpXchg(
    ptr_arg, ToAtomic(ctx, old_arg, atomic_ty), ToAtomic(ctx, new_arg, atomic_ty), dl.getABITypeAlign(atomic_ty),
    AtomicOrderingOf(sm, "success_order"),
    AtomicOrderingOf(sm, "failure_order"));
  cmpxchg_inst->setWeak(true);

  // Repack
  const auto uid = "." + utils::Uid();
  auto packed = llvm::cast<llvm::Value>(llvm::PoisonValue::get(ret_ty));
  packed = ctx->Builder.CreateInsertValue(
    packed, FromAtomic(ctx, ctx->Builder.CreateExtractValue(cmpxchg_inst, {0}, "compex.value" + uid), elem_ty), {0},
    "compex.packed" + uid);
  packed = ctx->Builder.CreateInsertValue(
    packed, ctx->Builder.CreateExtractValue(cmpxchg_inst, {1}, "compex.flag" + uid), {1}, "compex.packed" + uid);
  ctx->Builder.CreateRet(packed);
}

auto spp::codegen::fn_impls::StdThreadingAtomicFetchNot(
  SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *) -> void {
  //
  using asts::generate::common_types_precompiled::SELF_VAR;
  const auto self_sym = sm->CurrentScope->FindVarSymbol(SELF_VAR.get(), true);
  const auto ptr_ty = llvm::PointerType::get(*ctx->Context, 0);
  const auto self_ptr = ctx->Builder.CreateLoad(ptr_ty, self_sym->LlvmInfo->Alloca, "atomic.fetch_not.self");

  const auto atom_ty = llvm::cast<llvm::StructType>(
    GetLlvmTypeOf(self_sym->TypeRefIn(*sm->CurrentScope).WithoutConvention(), ctx));
  const auto val_field_ptr = ctx->Builder.CreateStructGEP(atom_ty, self_ptr, 0, "atomic.fetch_not.val_ptr");
  const auto val_ty = atom_ty->getElementType(0);
  const auto val_arg = llvm::ConstantInt::getBool(*ctx->Context, true);

  auto const &dl = ctx->Module->getDataLayout();
  const auto atomic_ty = AtomicTy(ctx, val_ty);
  const auto rmw_inst = ctx->Builder.CreateAtomicRMW(
    ApplyAtomicRmwOp(AtomicRmwOp::Xor), val_field_ptr, ToAtomic(ctx, val_arg, atomic_ty),
    dl.getABITypeAlign(atomic_ty), AtomicOrderingOf(sm, "order"));
  ctx->Builder.CreateRet(FromAtomic(ctx, rmw_inst, val_ty));
}

#pragma GCC diagnostic pop

module;
#include <spp/macros.hpp>

module spp.codegen.builtins;
import spp.analyse.utils.comp_time_intrinsics;
import spp.analyse.utils.drop_utils;
import spp.asts.boolean_literal_ast;
import spp.asts.float_literal_ast;
import spp.asts.integer_literal_ast;
import spp.codegen.llvm_fn_impls;
import spp.codegen.runtime_checks;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts, FunctionPrototypeAst);
use_alias(spp::asts::meta, CompilerMetaData);

namespace spp::codegen::builtins {
  namespace ct = analyse::utils::comp_time_intrinsics;
  using fn_impls::AtomicRmwOp;
  using fn_impls::BinOp;
  using fn_impls::ConvOp;
  using fn_impls::UnOp;
  using LlvmImplFn = decltype(LoweredFnImpl::LlvmImpl);

  /// File the builtin "name": how it is lowered, how it is computed at compile time if it can be, and the generic
  /// parameter whose destructor its lowering calls, if any ("T" for "drop"), and how a direct call to it is lowered
  /// in place, if it is (a branch hint).
  static auto Register(
    Map<Str, LoweredFnImpl> &map, Str const &name, LlvmImplFn llvm_impl,
    Unique<ct::CompTimeFn> cmp_impl = nullptr, Str drops_gn = "",
    decltype(LoweredFnImpl::CallSiteImpl) call_site_impl = nullptr, Pair<Str, Str> vtable_gns = {})
    -> LoweredFnImpl&;

  /// A lowering that is one call to the shared builder "Fn" ("fn_impls::Simple*"), bound to what picks the
  /// operation: an operator, an LLVM intrinsic, a direction ("Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::Add)"). A
  /// builder that takes no return type (one that reads everything off the prototype) is given none. A builtin that is
  /// anything more keeps a function of its own.
  template <auto Fn, typename... Bound>
  static auto Bind(Bound... bound) -> LlvmImplFn {
    return [=](
      ScopeManager &sm, FunctionPrototypeAst const &proto, CompilerMetaData &meta, LlvmCtx &ctx, llvm::Type *ty) {
      if constexpr (std::is_invocable_v<
        decltype(Fn), ScopeManager &, FunctionPrototypeAst const &, CompilerMetaData &, LlvmCtx &, llvm::Type*,
        Bound const&...>) {
        Fn(sm, proto, meta, ctx, ty, bound...);
      }
      else { Fn(sm, proto, meta, ctx, bound...); }
    };
  }

  /// A branch hint, lowered at the call site to the condition expected to be
  /// "expected".
  static auto Expect(const bool expected) -> decltype(LoweredFnImpl::CallSiteImpl);

  /// "needs_drop[T]()" at compile time: the drop lookup resolves "Drop::drop"
  /// overloads, so it reads the mutable scope manager and the metadata.
  static auto NeedsDropAtCompTime(
    ct::CompTimeCtx const &ctx) -> Unique<asts::BooleanLiteralAst>;

  /// Generate the mapping of all S++ functions tagged with "!intrinsic" to the
  /// llvm function generator, and optionally the c++ comptime function
  /// generator.
  static auto MakeBuiltinFnMap() -> Map<Str, LoweredFnImpl>;
}

auto spp::codegen::builtins::NeedsDropAtCompTime(
  ct::CompTimeCtx const &ctx) -> Unique<asts::BooleanLiteralAst> {
  return asts::BooleanLiteralAst::FromCppVal(
    analyse::utils::drop_utils::NeedsDrop(*ctx.GnTypeArgs[0], *ctx.Sm, *ctx.Meta));
}

auto spp::codegen::builtins::Register(
  Map<Str, LoweredFnImpl> &map, Str const &name, LlvmImplFn llvm_impl,
  Unique<ct::CompTimeFn> cmp_impl, Str drops_gn,
  decltype(LoweredFnImpl::CallSiteImpl) call_site_impl, Pair<Str, Str> vtable_gns)
  -> LoweredFnImpl& {
  return map.emplace(name, LoweredFnImpl{
    .LlvmImpl = std::move(llvm_impl), .CompTimeImpl = std::move(cmp_impl),
    .Name = name, .DropsGn = std::move(drops_gn), .VtableGns = std::move(vtable_gns),
    .CallSiteImpl = std::move(call_site_impl)}).first->second;
}

auto spp::codegen::builtins::Expect(
  const bool expected) -> decltype(LoweredFnImpl::CallSiteImpl) {
  return [expected](auto const &args, auto &ctx) {
    return fn_impls::StdHintsExpect(args, ctx, expected);
  };
}

auto spp::codegen::builtins::MakeBuiltinFnMap() -> Map<Str, LoweredFnImpl> {
  auto map = Map<Str, LoweredFnImpl>{};

  Register(map, "std.array.Arr.new", fn_impls::StdArrayNew);
  Register(map, "std.array.Arr.iter_mov", Bind<&fn_impls::SimpleCoroIter>(false));
  Register(map, "std.array.Arr.reverse_iter_mov", Bind<&fn_impls::SimpleCoroIter>(true));
  Register(map, "std.array.Arr.fwd_ref", Bind<&fn_impls::SimpleCoroArrayFwd>());
  Register(map, "std.array.Arr.fwd_mut", Bind<&fn_impls::SimpleCoroArrayFwd>());

  Register(map, "std.vector.Vec.fwd_ref", Bind<&fn_impls::SimpleCoroVectorFwd>());
  Register(map, "std.vector.Vec.fwd_mut", Bind<&fn_impls::SimpleCoroVectorFwd>());

  Register(map, "std.generator.Gen.send", fn_impls::StdGeneratorSend);
  Register(map, "std.generator.Gen.drop", fn_impls::StdMemOpsDrop);
  Register(map, "std.generator.GenOnce.drop", fn_impls::StdMemOpsDrop);
  Register(map, "std.generator.GenOnce.send", fn_impls::StdGeneratorSend);

  Register(map, "std.string_view.StrView.slice_ref", Bind<&fn_impls::SimpleCoroViewSlice>());
  Register(map, "std.string_view.StrView.slice_mut", Bind<&fn_impls::SimpleCoroViewSlice>());

  Register(map, "std.view.View.index_ref", Bind<&fn_impls::SimpleCoroViewIndex>());
  Register(map, "std.view.View.index_mut", Bind<&fn_impls::SimpleCoroViewIndex>());
  Register(map, "std.view.View.slice_ref", Bind<&fn_impls::SimpleCoroViewSlice>());
  Register(map, "std.view.View.slice_mut", Bind<&fn_impls::SimpleCoroViewSlice>());
  Register(map, "std.view.View.iter_ref", Bind<&fn_impls::SimpleCoroViewIter>(false));
  Register(map, "std.view.View.iter_mut", Bind<&fn_impls::SimpleCoroViewIter>(false));
  Register(map, "std.view.View.reverse_iter_ref", Bind<&fn_impls::SimpleCoroViewIter>(true));
  Register(map, "std.view.View.reverse_iter_mut", Bind<&fn_impls::SimpleCoroViewIter>(true));

  Register(map, "std.mem.pointer.NonNull.read", fn_impls::StdNonNullRead);
  Register(map, "std.mem.pointer.NonNull.write", fn_impls::StdNonNullWrite);
  Register(map, "std.mem.pointer.NonNull.raw", fn_impls::StdNonNullRaw);
  Register(map, "std.mem.pointer.NonNull.erase_type", fn_impls::StdNonNullRetype);
  Register(map, "std.function.FunMov.drop", fn_impls::StdFunctionFunMovDrop);
  Register(map, "std.cffi.CClosure.from", fn_impls::StdCffiCClosureFrom);

  Register(map, "std.mem.pointer.NonNull.cast", fn_impls::StdNonNullRetype);
  Register(map, "std.mem.pointer.NonNull.add_bytes", Bind<&fn_impls::SimpleNonNullOffsetBytes>(false));
  Register(map, "std.mem.pointer.NonNull.sub_bytes", Bind<&fn_impls::SimpleNonNullOffsetBytes>(true));
  Register(map, "std.mem.pointer.NonNull.add", Bind<&fn_impls::SimpleNonNullOffset>(false));
  Register(map, "std.mem.pointer.NonNull.sub", Bind<&fn_impls::SimpleNonNullOffset>(true));
  Register(map, "std.mem.pointer.NonNull.pointee_size", Bind<&fn_impls::SimpleNonNullPointeeLayout>(false));
  Register(map, "std.mem.pointer.NonNull.pointee_align", Bind<&fn_impls::SimpleNonNullPointeeLayout>(true));
  Register(map, "std.mem.pointer.NonNull.drop_pointee", fn_impls::StdNonNullDropPointee, nullptr, "T");
  Register(map, "std.dynamic.is_exactly", fn_impls::StdDynamicIsExactly, nullptr, "", nullptr, {"Derived", "Base"});
  Register(map, "std.dynamic.narrow_ref", Bind<&fn_impls::SimpleDynNarrow>(true));
  Register(map, "std.dynamic.narrow_mut", Bind<&fn_impls::SimpleDynNarrow>(true));
  Register(map, "std.dynamic.narrow_pointer", Bind<&fn_impls::SimpleDynNarrow>(false));
  Register(map, "std.mem.pointer.NonNull.from_ptr_inner", fn_impls::StdNonNullFromMut);
  Register(map, "std.mem.pointer.NonNull.dangling", fn_impls::StdNonNullDangling);
  Register(map, "std.mem.pointer.Ptr.null", fn_impls::StdPtrNull);
  Register(map, "std.mem.pointer.Ptr.is_null", fn_impls::StdPtrIsNull);
  Register(map, "std.mem.pointer.Ptr.addr", fn_impls::StdPtrAddr);
  Register(map, "std.mem.pointer.NonNull.from_mut", fn_impls::StdNonNullFromMut);
  Register(map, "std.mem.pointer.NonNull.fwd_mut", Bind<&fn_impls::SimpleCoroNonNullFwd>());
  Register(map, "std.mem.pointer.NonNull.fwd_ref", Bind<&fn_impls::SimpleCoroNonNullFwd>());

  Register(map, "std.mem.volatile.Vol.read", fn_impls::StdVolRead);
  Register(map, "std.mem.volatile.Vol.write", fn_impls::StdVolWrite);
  Register(map, "std.mem.volatile.Vol.swap", fn_impls::StdVolReplace);

  Register(map, "std.mem.raw_buf.RawBuf.index_ref", Bind<&fn_impls::SimpleCoroViewIndex>());
  Register(map, "std.mem.raw_buf.RawBuf.index_mut", Bind<&fn_impls::SimpleCoroViewIndex>());
  Register(map, "std.mem.raw_buf.RawBuf.take_at", fn_impls::StdRawBufTakeAt);
  Register(map, "std.mem.raw_buf.RawBuf.place_at", fn_impls::StdRawBufPlaceAt);
  Register(map, "std.mem.raw_buf.RawBuf.shift", fn_impls::StdRawBufShift);
  Register(map, "std.mem.raw_buf.RawBuf.clear_range", fn_impls::StdRawBufClearRange, nullptr, "T");

  Register(
    map, "std.mem.ops.size_of", Bind<&fn_impls::SimpleMemLayout>(false, false),
    ct::MakeCompTimeFn(ct::StdMemOpsSizeOf));
  Register(map, "std.mem.ops.needs_drop", fn_impls::StdMemOpsNeedsDrop, ct::MakeCompTimeFn(NeedsDropAtCompTime));
  Register(map, "std.mem.ops.size_of_val", Bind<&fn_impls::SimpleMemLayout>(false, true));
  Register(
    map, "std.mem.ops.align_of", Bind<&fn_impls::SimpleMemLayout>(true, false),
    ct::MakeCompTimeFn(ct::StdMemOpsAlignOf));
  Register(map, "std.mem.ops.align_of_val", Bind<&fn_impls::SimpleMemLayout>(true, true));
  Register(map, "std.mem.ops.replace", fn_impls::StdMemOpsReplace);
  Register(map, "std.mem.ops.swap", fn_impls::StdMemOpsSwap);
  Register(map, "std.mem.ops.transmute", fn_impls::StdMemOpsTransmute);
  Register(map, "std.mem.ops.mem_copy", fn_impls::StdMemOpsMemCopy);
  Register(map, "std.mem.ops.mem_set", fn_impls::StdMemOpsMemSet);
  Register(map, "std.mem.ops.drop", fn_impls::StdMemOpsDrop, nullptr, "T");

  Register(map, "std.hints.black_box", fn_impls::StdHintsBlackBox);
  Register(map, "std.hints.black_box_ref", fn_impls::StdHintsBlackBox);
  Register(
    map, "std.hints.likely", fn_impls::StdHintsBranch, ct::MakeCompTimeFn(ct::StdHintsBranch), "", Expect(true));
  Register(
    map, "std.hints.unlikely", fn_impls::StdHintsBranch, ct::MakeCompTimeFn(ct::StdHintsBranch), "", Expect(false));
  Register(
    map, "std.hints.cold_path", fn_impls::StdHintsColdPath, ct::MakeCompTimeFn(ct::StdHintsColdPath), "",
    fn_impls::StdHintsColdPathMarker);

  Register(
    map, "std.intrinsics.sadd", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::SAddChecked),
    ct::MakeCompTimeFn(ct::StdIntrinsicsAdd));
  Register(
    map, "std.intrinsics.sadd_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::SAddChecked),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsAdd)));
  Register(
    map, "std.intrinsics.uadd", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::UAddChecked),
    ct::MakeCompTimeFn(ct::StdIntrinsicsAdd));
  Register(
    map, "std.intrinsics.uadd_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::UAddChecked),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsAdd)));
  Register(
    map, "std.intrinsics.ssub", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::SSubChecked),
    ct::MakeCompTimeFn(ct::StdIntrinsicsSub));
  Register(
    map, "std.intrinsics.ssub_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::SSubChecked),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsSub)));
  Register(
    map, "std.intrinsics.usub", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::USubChecked),
    ct::MakeCompTimeFn(ct::StdIntrinsicsSub));
  Register(
    map, "std.intrinsics.usub_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::USubChecked),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsSub)));
  Register(
    map, "std.intrinsics.smul", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::SMulChecked),
    ct::MakeCompTimeFn(ct::StdIntrinsicsMul));
  Register(
    map, "std.intrinsics.smul_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::SMulChecked),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsMul)));
  Register(
    map, "std.intrinsics.umul", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::UMulChecked),
    ct::MakeCompTimeFn(ct::StdIntrinsicsMul));
  Register(
    map, "std.intrinsics.umul_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::UMulChecked),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsMul)));
  Register(
    map, "std.intrinsics.sdiv", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::SDiv),
    ct::MakeCompTimeFn(ct::StdIntrinsicsDiv))
    .Check = CompTimeCheck::NonZeroDivisor;
  Register(
    map, "std.intrinsics.sdiv_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::SDiv),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsDiv)))
    .Check = CompTimeCheck::NonZeroDivisor;
  Register(
    map, "std.intrinsics.udiv", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::UDiv),
    ct::MakeCompTimeFn(ct::StdIntrinsicsDiv))
    .Check = CompTimeCheck::NonZeroDivisor;
  Register(
    map, "std.intrinsics.udiv_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::UDiv),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsDiv)))
    .Check = CompTimeCheck::NonZeroDivisor;
  Register(
    map, "std.intrinsics.srem", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::SRem),
    ct::MakeCompTimeFn(ct::StdIntrinsicsRem))
    .Check = CompTimeCheck::NonZeroDivisor;
  Register(
    map, "std.intrinsics.srem_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::SRem),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsRem)))
    .Check = CompTimeCheck::NonZeroDivisor;
  Register(
    map, "std.intrinsics.urem", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::URem),
    ct::MakeCompTimeFn(ct::StdIntrinsicsRem))
    .Check = CompTimeCheck::NonZeroDivisor;
  Register(
    map, "std.intrinsics.urem_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::URem),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsRem)))
    .Check = CompTimeCheck::NonZeroDivisor;
  Register(
    map, "std.intrinsics.sneg", Bind<&fn_impls::SimpleIntrinsicUnop>(UnOp::Neg),
    ct::MakeCompTimeFn(ct::StdIntrinsicsSneg));
  Register(
    map, "std.intrinsics.bit_shl", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::Shl),
    ct::MakeCompTimeFn(ct::StdIntrinsicsBitShl))
    .Check = CompTimeCheck::ShiftInWidth;
  Register(
    map, "std.intrinsics.bit_shl_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::Shl),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsBitShl)))
    .Check = CompTimeCheck::ShiftInWidth;
  Register(
    map, "std.intrinsics.bit_shr", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::LShr),
    ct::MakeCompTimeFn(ct::StdIntrinsicsBitShr))
    .Check = CompTimeCheck::ShiftInWidth;
  Register(
    map, "std.intrinsics.bit_shr_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::LShr),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsBitShr)))
    .Check = CompTimeCheck::ShiftInWidth;
  Register(
    map, "std.intrinsics.bit_ashr", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::AShr),
    ct::MakeCompTimeFn(ct::StdIntrinsicsBitAShr))
    .Check = CompTimeCheck::ShiftInWidth;
  Register(
    map, "std.intrinsics.bit_ashr_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::AShr),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsBitAShr)))
    .Check = CompTimeCheck::ShiftInWidth;
  Register(
    map, "std.intrinsics.bit_ior", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::Or),
    ct::MakeCompTimeFn(ct::StdIntrinsicsBitIor));
  Register(
    map, "std.intrinsics.bit_ior_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::Or),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsBitIor)));
  Register(
    map, "std.intrinsics.bit_and", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::And),
    ct::MakeCompTimeFn(ct::StdIntrinsicsBitAnd));
  Register(
    map, "std.intrinsics.bit_and_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::And),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsBitAnd)));
  Register(
    map, "std.intrinsics.bit_xor", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::Xor),
    ct::MakeCompTimeFn(ct::StdIntrinsicsBitXor));
  Register(
    map, "std.intrinsics.bit_xor_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::Xor),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsBitXor)));
  Register(
    map, "std.intrinsics.bit_not", Bind<&fn_impls::SimpleIntrinsicUnop>(UnOp::Not),
    ct::MakeCompTimeFn(ct::StdIntrinsicsBitNot));
  Register(
    map, "std.intrinsics.bit_not_assign", Bind<&fn_impls::SimpleIntrinsicUnopAssign>(UnOp::Not),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsBitNot)));
  Register(
    map, "std.intrinsics.eq", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::ICmpEQ),
    ct::MakeCompTimeFn(ct::StdIntrinsicsEq));
  Register(
    map, "std.intrinsics.oeq", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FCmpOEQ),
    ct::MakeCompTimeFn(ct::StdIntrinsicsOeq));
  Register(
    map, "std.intrinsics.ne", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::ICmpNE),
    ct::MakeCompTimeFn(ct::StdIntrinsicsNe));
  Register(
    map, "std.intrinsics.une", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FCmpUNE),
    ct::MakeCompTimeFn(ct::StdIntrinsicsUne));
  Register(
    map, "std.intrinsics.slt", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::ICmpSLT),
    ct::MakeCompTimeFn(ct::StdIntrinsicsLt));
  Register(
    map, "std.intrinsics.ult", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::ICmpULT),
    ct::MakeCompTimeFn(ct::StdIntrinsicsLt));
  Register(
    map, "std.intrinsics.olt", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FCmpOLT),
    ct::MakeCompTimeFn(ct::StdIntrinsicsOlt));
  Register(
    map, "std.intrinsics.sle", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::ICmpSLE),
    ct::MakeCompTimeFn(ct::StdIntrinsicsLe));
  Register(
    map, "std.intrinsics.ule", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::ICmpULE),
    ct::MakeCompTimeFn(ct::StdIntrinsicsLe));
  Register(
    map, "std.intrinsics.ole", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FCmpOLE),
    ct::MakeCompTimeFn(ct::StdIntrinsicsOle));
  Register(
    map, "std.intrinsics.sgt", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::ICmpSGT),
    ct::MakeCompTimeFn(ct::StdIntrinsicsGt));
  Register(
    map, "std.intrinsics.ugt", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::ICmpUGT),
    ct::MakeCompTimeFn(ct::StdIntrinsicsGt));
  Register(
    map, "std.intrinsics.ogt", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FCmpOGT),
    ct::MakeCompTimeFn(ct::StdIntrinsicsOgt));
  Register(
    map, "std.intrinsics.sge", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::ICmpSGE),
    ct::MakeCompTimeFn(ct::StdIntrinsicsGe));
  Register(
    map, "std.intrinsics.uge", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::ICmpUGE),
    ct::MakeCompTimeFn(ct::StdIntrinsicsGe));
  Register(
    map, "std.intrinsics.oge", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FCmpOGE),
    ct::MakeCompTimeFn(ct::StdIntrinsicsOge));
  Register(
    map, "std.intrinsics.min_val", Bind<&fn_impls::SimpleLimit>(false), ct::MakeCompTimeFn(ct::StdIntrinsicsMinVal));
  Register(
    map, "std.intrinsics.max_val", Bind<&fn_impls::SimpleLimit>(true), ct::MakeCompTimeFn(ct::StdIntrinsicsMaxVal));
  Register(
    map, "std.intrinsics.smax", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::smax),
    ct::MakeCompTimeFn(ct::StdIntrinsicsMax));
  Register(
    map, "std.intrinsics.umax", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::umax),
    ct::MakeCompTimeFn(ct::StdIntrinsicsMax));
  Register(
    map, "std.intrinsics.smin", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::smin),
    ct::MakeCompTimeFn(ct::StdIntrinsicsMin));
  Register(
    map, "std.intrinsics.umin", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::umin),
    ct::MakeCompTimeFn(ct::StdIntrinsicsMin));
  Register(
    map, "std.intrinsics.scmp", Bind<&fn_impls::SimpleThreeWayCmp>(true), ct::MakeCompTimeFn(ct::StdIntrinsicsCmp));
  Register(
    map, "std.intrinsics.ucmp", Bind<&fn_impls::SimpleThreeWayCmp>(false), ct::MakeCompTimeFn(ct::StdIntrinsicsCmp));
  // Float arithmetic is checked as integer arithmetic is (when "[binary.codegen] float_checks" is on): "float_add" and
  // the rest stop on IEEE's invalid, division-by-zero and overflow exceptions. "*_ieee" is IEEE's non-stop result,
  // as "*_wrapping" is for integers, and "*_raised" the result and whether it raised, as "*_overflow" is.
  Register(
    map, "std.intrinsics.float_add", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FAddChecked),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFadd));
  Register(
    map, "std.intrinsics.float_add_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::FAddChecked),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsFadd)));
  Register(
    map, "std.intrinsics.float_add_ieee", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FAdd),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFadd));
  Register(map, "std.intrinsics.float_add_raised", Bind<&fn_impls::SimpleFloatRaised>(BinOp::FAdd, false));
  Register(
    map, "std.intrinsics.float_sub", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FSubChecked),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFsub));
  Register(
    map, "std.intrinsics.float_sub_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::FSubChecked),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsFsub)));
  Register(
    map, "std.intrinsics.float_sub_ieee", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FSub),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFsub));
  Register(map, "std.intrinsics.float_sub_raised", Bind<&fn_impls::SimpleFloatRaised>(BinOp::FSub, false));
  Register(
    map, "std.intrinsics.float_mul", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FMulChecked),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFmul));
  Register(
    map, "std.intrinsics.float_mul_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::FMulChecked),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsFmul)));
  Register(
    map, "std.intrinsics.float_mul_ieee", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FMul),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFmul));
  Register(map, "std.intrinsics.float_mul_raised", Bind<&fn_impls::SimpleFloatRaised>(BinOp::FMul, false));
  Register(
    map, "std.intrinsics.float_div", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FDivChecked),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFdiv))
    .Check = CompTimeCheck::NonZeroDivisor;
  Register(
    map, "std.intrinsics.float_div_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::FDivChecked),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsFdiv)))
    .Check = CompTimeCheck::NonZeroDivisor;
  Register(
    map, "std.intrinsics.float_div_ieee", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FDiv),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFdiv));
  Register(map, "std.intrinsics.float_div_raised", Bind<&fn_impls::SimpleFloatRaised>(BinOp::FDiv, false));
  Register(
    map, "std.intrinsics.float_rem", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FRemChecked),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFrem));
  Register(
    map, "std.intrinsics.float_rem_assign", Bind<&fn_impls::SimpleIntrinsicBinopAssign>(BinOp::FRemChecked),
    ct::Assigning(ct::MakeCompTimeFn(ct::StdIntrinsicsFrem)));
  Register(
    map, "std.intrinsics.float_rem_ieee", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::FRem),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFrem));
  Register(map, "std.intrinsics.float_rem_raised", Bind<&fn_impls::SimpleFloatRaised>(BinOp::FRem, false));
  Register(
    map, "std.intrinsics.float_neg", Bind<&fn_impls::SimpleIntrinsicUnop>(UnOp::FNeg),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFneg));
  Register(map, "std.intrinsics.float_sqrt", Bind<&fn_impls::SimpleIntrinsicUnop>(UnOp::FSqrtChecked));
  Register(map, "std.intrinsics.float_sqrt_ieee", Bind<&fn_impls::SimpleIntrinsicUnop>(UnOp::FSqrt));
  Register(map, "std.intrinsics.float_sqrt_raised", Bind<&fn_impls::SimpleFloatRaised>(BinOp::FAdd, true));
  Register(map, "std.intrinsics.float_powf", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Pow));
  Register(map, "std.intrinsics.float_powf_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::pow));
  Register(map, "std.intrinsics.float_fma", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Fma));
  Register(map, "std.intrinsics.float_fma_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::fma));
  Register(map, "std.intrinsics.float_sin", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Sin));
  Register(map, "std.intrinsics.float_sin_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::sin));
  Register(map, "std.intrinsics.float_cos", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Cos));
  Register(map, "std.intrinsics.float_cos_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::cos));
  Register(map, "std.intrinsics.float_tan", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Tan));
  Register(map, "std.intrinsics.float_tan_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::tan));
  Register(map, "std.intrinsics.float_asin", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Asin));
  Register(map, "std.intrinsics.float_asin_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::asin));
  Register(map, "std.intrinsics.float_acos", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Acos));
  Register(map, "std.intrinsics.float_acos_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::acos));
  Register(map, "std.intrinsics.float_atan", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Atan));
  Register(map, "std.intrinsics.float_atan_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::atan));
  Register(map, "std.intrinsics.float_atan2", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Atan2));
  Register(map, "std.intrinsics.float_atan2_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::atan2));
  Register(map, "std.intrinsics.float_sinh", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Sinh));
  Register(map, "std.intrinsics.float_sinh_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::sinh));
  Register(map, "std.intrinsics.float_cosh", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Cosh));
  Register(map, "std.intrinsics.float_cosh_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::cosh));
  Register(map, "std.intrinsics.float_tanh", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Tanh));
  Register(map, "std.intrinsics.float_tanh_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::tanh));
  Register(map, "std.intrinsics.float_exp", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Exp));
  Register(map, "std.intrinsics.float_exp_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::exp));
  Register(map, "std.intrinsics.float_exp2", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Exp2));
  Register(map, "std.intrinsics.float_exp2_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::exp2));
  Register(map, "std.intrinsics.float_exp10", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Exp10));
  Register(map, "std.intrinsics.float_exp10_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::exp10));
  Register(map, "std.intrinsics.float_log", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Log));
  Register(map, "std.intrinsics.float_log_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::log));
  Register(map, "std.intrinsics.float_log2", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Log2));
  Register(map, "std.intrinsics.float_log2_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::log2));
  Register(map, "std.intrinsics.float_log10", Bind<&fn_impls::SimpleCheckedFloatMath>(FloatOp::Log10));
  Register(map, "std.intrinsics.float_log10_ieee", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::log10));
  Register(
    map, "std.intrinsics.float_abs", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::fabs),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFabs));
  Register(
    map, "std.intrinsics.float_max_val", Bind<&fn_impls::SimpleLimit>(true),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFmaxVal));
  Register(
    map, "std.intrinsics.float_min_val", Bind<&fn_impls::SimpleLimit>(false),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFminVal));
  Register(
    map, "std.intrinsics.float_max", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::maximum),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFmax));
  Register(
    map, "std.intrinsics.float_min", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::minimum),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFmin));
  Register(
    map, "std.intrinsics.float_copysign", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::copysign));
  Register(
    map, "std.intrinsics.float_floor", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::floor),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFfloor));
  Register(
    map, "std.intrinsics.float_ceil", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::ceil),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFceil));
  Register(
    map, "std.intrinsics.float_trunc", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::trunc),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFtrunc));
  Register(
    map, "std.intrinsics.float_round", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::round),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFround));
  Register(
    map, "std.intrinsics.float_round_even", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::roundeven),
    ct::MakeCompTimeFn(ct::StdIntrinsicsFroundEven));
  Register(
    map, "std.intrinsics.bitreverse", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::bitreverse));
  Register(map, "std.intrinsics.bswap", fn_impls::StdIntrinsicsBswap);
  Register(map, "std.intrinsics.ctlz", Bind<&fn_impls::SimpleBitCount>(llvm::Intrinsic::ctlz));
  Register(map, "std.intrinsics.cttz", Bind<&fn_impls::SimpleBitCount>(llvm::Intrinsic::cttz));
  Register(map, "std.intrinsics.ctpop", Bind<&fn_impls::SimpleBitCount>(llvm::Intrinsic::ctpop));
  Register(map, "std.intrinsics.fshl", Bind<&fn_impls::SimpleFunnelShift>(llvm::Intrinsic::fshl));
  Register(map, "std.intrinsics.fshr", Bind<&fn_impls::SimpleFunnelShift>(llvm::Intrinsic::fshr));

  Register(map, "std.intrinsics.umul_wide", Bind<&fn_impls::SimpleWideMul>(false));
  Register(map, "std.intrinsics.smul_wide", Bind<&fn_impls::SimpleWideMul>(true));
  Register(map, "std.intrinsics.load_unaligned", fn_impls::StdIntrinsicsLoadUnaligned);
  Register(map, "std.intrinsics.store_unaligned", fn_impls::StdIntrinsicsStoreUnaligned);
  Register(map, "std.intrinsics.bytes_eq_mask", Bind<&fn_impls::SimpleBytesMask>(true));
  Register(map, "std.intrinsics.bytes_msb_mask", Bind<&fn_impls::SimpleBytesMask>(false));
  Register(map, "std.intrinsics.prefetch_read", Bind<&fn_impls::SimplePrefetch>(false));
  Register(map, "std.intrinsics.prefetch_write", Bind<&fn_impls::SimplePrefetch>(true));

  Register(map, "std.intrinsics.sadd_overflow", Bind<&fn_impls::SimpleOverflowPair>(BinOp::SAddChecked));
  Register(map, "std.intrinsics.uadd_overflow", Bind<&fn_impls::SimpleOverflowPair>(BinOp::UAddChecked));
  Register(map, "std.intrinsics.ssub_overflow", Bind<&fn_impls::SimpleOverflowPair>(BinOp::SSubChecked));
  Register(map, "std.intrinsics.usub_overflow", Bind<&fn_impls::SimpleOverflowPair>(BinOp::USubChecked));
  Register(map, "std.intrinsics.smul_overflow", Bind<&fn_impls::SimpleOverflowPair>(BinOp::SMulChecked));
  Register(map, "std.intrinsics.umul_overflow", Bind<&fn_impls::SimpleOverflowPair>(BinOp::UMulChecked));
  Register(map, "std.intrinsics.sadd_saturating", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::sadd_sat));
  Register(map, "std.intrinsics.uadd_saturating", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::uadd_sat));
  Register(map, "std.intrinsics.ssub_saturating", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::ssub_sat));
  Register(map, "std.intrinsics.usub_saturating", Bind<&fn_impls::SimpleIntrinsicCall>(llvm::Intrinsic::usub_sat));
  Register(map, "std.intrinsics.sshl_saturating", Bind<&fn_impls::SimpleSaturatingShift>(true));
  Register(map, "std.intrinsics.ushl_saturating", Bind<&fn_impls::SimpleSaturatingShift>(false));
  Register(map, "std.intrinsics.sadd_wrapping", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::Add));
  Register(map, "std.intrinsics.uadd_wrapping", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::Add));
  Register(map, "std.intrinsics.ssub_wrapping", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::Sub));
  Register(map, "std.intrinsics.usub_wrapping", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::Sub));
  Register(map, "std.intrinsics.smul_wrapping", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::Mul));
  Register(map, "std.intrinsics.umul_wrapping", Bind<&fn_impls::SimpleIntrinsicBinop>(BinOp::Mul));

  Register(map, "std.intrinsics.sitofp", Bind<&fn_impls::SimpleIntrinsicConv>(ConvOp::SIToFP));
  Register(map, "std.intrinsics.uitofp", Bind<&fn_impls::SimpleIntrinsicConv>(ConvOp::UIToFP));
  Register(map, "std.intrinsics.fptrunc", Bind<&fn_impls::SimpleIntrinsicConv>(ConvOp::FPTrunc));
  // A float narrowed with no check (IEEE's infinity past the range), as "float_*_ieee" are.
  Register(map, "std.intrinsics.fptrunc_ieee", Bind<&fn_impls::SimpleIntrinsicConv>(ConvOp::FPTruncIeee));
  Register(map, "std.intrinsics.strunc", Bind<&fn_impls::SimpleIntrinsicConv>(ConvOp::Trunc));
  Register(map, "std.intrinsics.utrunc", Bind<&fn_impls::SimpleIntrinsicConv>(ConvOp::Trunc));
  Register(map, "std.intrinsics.szext", Bind<&fn_impls::SimpleIntrinsicConv>(ConvOp::SExt));
  Register(map, "std.intrinsics.uzext", Bind<&fn_impls::SimpleIntrinsicConv>(ConvOp::ZExt));
  Register(map, "std.intrinsics.fpext", Bind<&fn_impls::SimpleIntrinsicConv>(ConvOp::FPExt));
  Register(map, "std.intrinsics.bit_cast", Bind<&fn_impls::SimpleIntrinsicConv>(ConvOp::BitCast));

  Register(map, "std.intrinsics.fptosi", Bind<&fn_impls::SimpleIntrinsicConv>(ConvOp::FPToSI));
  Register(map, "std.intrinsics.fptoui", Bind<&fn_impls::SimpleIntrinsicConv>(ConvOp::FPToUI));
  Register(map, "std.intrinsics.fpclass", fn_impls::StdIntrinsicsFpclass);

  Register(
    map, "std.num.sized_floating_point.SizedFloatingPoint.neg_one", Bind<&fn_impls::SimpleConst>(true, -1.0),
    ct::MakeCompTimeFn(ct::StdNumFloatNegOne));
  Register(
    map, "std.num.sized_floating_point.SizedFloatingPoint.is_zero", Bind<&fn_impls::SimpleIntrinsicIsConst>(true, 0.0));
  Register(
    map, "std.num.sized_floating_point.SizedFloatingPoint.zero", Bind<&fn_impls::SimpleConst>(true, 0.0),
    ct::MakeCompTimeFn(ct::StdNumFloatZero));
  Register(
    map, "std.num.sized_floating_point.SizedFloatingPoint.is_one", Bind<&fn_impls::SimpleIntrinsicIsConst>(true, 1.0));
  Register(
    map, "std.num.sized_floating_point.SizedFloatingPoint.one", Bind<&fn_impls::SimpleConst>(true, 1.0),
    ct::MakeCompTimeFn(ct::StdNumFloatOne));
  Register(
    map, "std.num.sized_integer_signed.SizedIntegerSigned.neg_one", Bind<&fn_impls::SimpleConst>(false, -1),
    ct::MakeCompTimeFn(ct::StdNumIntNegOne));
  Register(
    map, "std.num.sized_integer.SizedInteger.is_zero", Bind<&fn_impls::SimpleIntrinsicIsConst>(false, 0.0));
  Register(
    map, "std.num.sized_integer.SizedInteger.zero", Bind<&fn_impls::SimpleConst>(false, 0),
    ct::MakeCompTimeFn(ct::StdNumIntZero));
  Register(
    map, "std.num.sized_integer.SizedInteger.one", Bind<&fn_impls::SimpleConst>(false, 1),
    ct::MakeCompTimeFn(ct::StdNumIntOne));
  Register(
    map, "std.num.sized_integer.SizedInteger.two", Bind<&fn_impls::SimpleConst>(false, 2),
    ct::MakeCompTimeFn(ct::StdNumIntTwo));

  Register(map, "std.debug.breakpoint_internal", fn_impls::StdDebugBreakpointInternal);

  Register(map, "std.threading.atomic.atomic_fence_inner", fn_impls::StdThreadingAtomicFenceInner);
  Register(map, "std.threading.atomic.atomic_load_inner", fn_impls::StdThreadingAtomicLoadInner);
  Register(map, "std.threading.atomic.atomic_store_inner", fn_impls::StdThreadingAtomicStoreInner);
  Register(map, "std.threading.atomic.atomic_compex_inner", Bind<&fn_impls::SimpleCompex>(false));
  Register(map, "std.threading.atomic.atomic_compex_weak_inner", Bind<&fn_impls::SimpleCompex>(true));
  Register(map, "std.threading.atomic.Atom.exchange", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::Xchg));
  Register(map, "std.threading.atomic.Atom.fetch_and", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::And));
  Register(map, "std.threading.atomic.Atom.fetch_nand", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::Nand));
  Register(map, "std.threading.atomic.Atom.fetch_or", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::Or));
  Register(map, "std.threading.atomic.Atom.fetch_xor", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::Xor));
  Register(map, "std.threading.atomic.Atom.is_lock_free", fn_impls::StdThreadingAtomicIsLockFree);
  Register(map, "std.threading.atomic.Atom.fetch_not", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::Xor));
  Register(map, "std.threading.atomic.Atom.fetch_add", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::Add));
  Register(map, "std.threading.atomic.Atom.fetch_sub", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::Sub));
  Register(map, "std.threading.atomic.Atom.fetch_fadd", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::FAdd));
  Register(map, "std.threading.atomic.Atom.fetch_fsub", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::FSub));
  Register(map, "std.threading.atomic.Atom.fetch_fmax", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::FMaximum));
  Register(map, "std.threading.atomic.Atom.fetch_fmin", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::FMinimum));
  Register(map, "std.threading.atomic.Atom.fetch_smax", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::Max));
  Register(map, "std.threading.atomic.Atom.fetch_umax", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::UMax));
  Register(map, "std.threading.atomic.Atom.fetch_smin", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::Min));
  Register(map, "std.threading.atomic.Atom.fetch_umin", Bind<&fn_impls::SimpleAtomicFetchRmw>(AtomicRmwOp::UMin));
  return map;
}

// Defined here, not inline in the interface: MSVC emits no definition
// for an exported inline variable with a dynamic initialiser.
const spp::Map<spp::Str, spp::codegen::builtins::LoweredFnImpl> spp::codegen::builtins::kBuiltinFuncs =
  MakeBuiltinFnMap();

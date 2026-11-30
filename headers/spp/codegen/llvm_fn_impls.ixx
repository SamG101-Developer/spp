module;
#include <spp/macros.hpp>

export module spp.codegen.llvm_fn_impls;
import spp.utils.types;
import llvm;
import std;

use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct VariableSymbol);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct TypeAst);
use(spp::asts::meta, struct CompilerMetaData);
use(spp::codegen, struct LlvmCtx);

export namespace spp::codegen::fn_impls {
  /// The binary operation enums that are used for all the maths and boolean
  /// lowering functions. All standard math is "checked" for safety. Shareable
  /// across the signature "(T, T) -> T" or "(T, T) -> Bool".
  enum class BinOp {
    Add, Sub, Mul, SDiv, UDiv, SRem, URem, Shl, LShr, AShr, Or, And, Xor,
    ICmpEQ, ICmpNE, ICmpSLT, ICmpULT, ICmpSLE, ICmpULE, ICmpSGT, ICmpUGT,
    ICmpSGE, ICmpUGE, FCmpOEQ, FCmpUNE, FCmpOLT, FCmpOLE, FCmpOGT, FCmpOGE,
    FAdd, FSub, FMul, FDiv, FRem, SAddChecked, UAddChecked, SSubChecked,
    USubChecked, SMulChecked, UMulChecked, FAddChecked, FSubChecked,
    FMulChecked, FDivChecked, FRemChecked,
  };

  /// The unary arithmetic operations shareable across the signature "(T) -> T".
  enum class UnOp {
    Neg, Not, FNeg, FSqrt, FSqrtChecked
  };

  /// Value-conversion operations: "(Src) -> Dest", where "Src" and "Dest" can
  /// differ.
  enum class ConvOp {
    SIToFP, UIToFP, FPTrunc, FPTruncIeee, Trunc, SExt, ZExt, FPExt, BitCast, FPToSI, FPToUI
  };

  /// The maths functions a float check names ("SimpleCheckedFloatMath"): each is
  /// an LLVM intrinsic of one operand, or two for "Atan2" and "Pow".
  enum class FloatMathFn {
    Exp, Exp2, Exp10, Log, Log2, Log10, Sin, Cos, Tan, Asin, Acos, Atan, Atan2,
    Sinh, Cosh, Tanh, Pow
  };

  /// Atomic read-modify-write operations shareable across the atomic methods
  /// "Atom[T]::fetch_*"/"exchange".
  enum class AtomicRmwOp {
    Xchg, Add, Sub, And, Nand, Or, Xor, Max, Min, UMax, UMin, FAdd, FSub, FMaximum,
    FMinimum
  };

  /// =========================================================================
  /// Layer 1: function + entry-block creation. The root every other layer is
  /// built on.
  /// =========================================================================

  /// Create the mangled LLVM function for the prototype with the given
  /// signature, plus its entry block, and leave the builder's insert point set
  /// there. This lifts out the name/function-type/function-create/entry-block
  /// boilerplate that would otherwise need to be added to every handwritten
  /// intrinsic wrapper function.
  auto SimpleCreateFn(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ret_ty,
    Vec<llvm::Type*> const &param_tys) -> llvm::Function*;

  /// =========================================================================
  /// Layer 2: one builder per repeated function-body "shape", parameterised by
  /// a scoped enum (no closures, no macros, no templates) identifying which
  /// operation to apply.
  /// =========================================================================

  /// True if "op" is a comparison, and therefore returns "Bool" (i1) rather
  /// than the operand type.
  auto IsCompareBinOp(BinOp op) -> bool;

  /// Build the actual instruction for a "BinOp" on operands "a" and "b".
  auto ApplyBinOp(
    LlvmCtx *ctx, BinOp op, llvm::Value *a, llvm::Value *b) -> llvm::Value*;

  /// Build the actual instruction for a "UnOp" on operand "a".
  auto ApplyUnOp(
    LlvmCtx *ctx, UnOp op, llvm::Value *a) -> llvm::Value*;

  /// Build the actual instruction for a "ConvOp" converting "a" to "dest_ty".
  auto ApplyConvOp(
    LlvmCtx *ctx, ConvOp op, llvm::Value *a, llvm::Type *dest_ty) -> llvm::Value*;

  /// "(T, T) -> T" (or "-> Bool" for comparison ops): apply a "BinOp" to the
  /// two incoming arguments and return it.
  auto SimpleIntrinsicBinop(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, BinOp op) -> void;

  /// "(&mut T, T) -> Void": load the current value out of the first (pointer)
  /// argument, apply a "BinOp" against the second argument, and store the
  /// result back - the "_assign" (compound-assignment) shape.
  auto SimpleIntrinsicBinopAssign(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, BinOp op) -> void;

  /// "(T) -> T": apply a "UnOp" to the incoming argument and return it.
  auto SimpleIntrinsicUnop(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, UnOp op) -> void;

  /// "(&mut T) -> Void": load the current value out of the (pointer) argument,
  /// apply a "UnOp", and store it back.
  auto SimpleIntrinsicUnopAssign(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, UnOp op) -> void;

  /// "(Src) -> Dest": apply a "ConvOp" to the incoming argument. Unlike every
  /// other builder here, the return type is not "ty" - it's derived from
  /// "proto"'s own declared return type, since conversions genuinely go from
  /// one type to a different one (e.g. "S32 -> F64"); "ty" is only the source/
  /// operand type.
  auto SimpleIntrinsicConv(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, ConvOp op) -> void;

  /// "(T) -> Bool": compare the incoming argument for equality against a fixed
  /// constant (e.g. "is_zero"/"is_one").
  auto SimpleIntrinsicIsConst(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, bool is_float, double value) -> void;

  /// Map an "AtomicRmwOp" to the underlying "llvm::AtomicRMWInst::BinOp". Todo:
  /// Just use the original enum?
  auto ApplyAtomicRmwOp(
    AtomicRmwOp op) -> llvm::AtomicRMWInst::BinOp;

  /// "(&self, val: T, order: U8) -> T": The fetch/exchange atomic methods all
  /// share this shape - atomically apply an "AtomicRmwOp" between "self.val"
  /// and "val", returning "self.val"'s value from before the operation (which
  /// is exactly what "llvm.atomicrmw" itself returns, so no extra load/store
  /// logic is needed).
  auto SimpleAtomicFetchRmw(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, AtomicRmwOp op) -> void;

  /// "(T, T) -> T": call a two-operand LLVM intrinsic directly (e.g.
  /// "llvm.smax") and return its result as-is - for intrinsics whose result
  /// type genuinely is "T" (unlike, say, the "with.overflow" family below).
  auto SimpleBinaryIntrinsicCall(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty,
    llvm::Intrinsic::IndependentIntrinsics intrinsic) -> void;

  /// "(T, T) -> (T, Bool)": call a two-operand "with.overflow"-shaped LLVM
  /// intrinsic (e.g. "llvm.sadd.with.overflow"), whose result is already the
  /// literal struct "{T, i1}" that "(T, Bool)" lowers to, so it's returned
  /// as-is.
  auto SimpleBinaryIntrinsicCallOverflow(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty,
    llvm::Intrinsic::IndependentIntrinsics intrinsic) -> void;

  /// "(T, T) -> (T, Bool)" (or "(T) -> (T, Bool)" for a square root): a float
  /// operation's IEEE result, and whether it raised one of the exceptions a
  /// float check stops on (invalid, division by zero, overflow), with no
  /// check. "op" is the plain operation ("FAdd", ..., or "FSqrt" through
  /// "unary").
  auto SimpleFloatRaised(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, BinOp op, bool unary) -> void;

  /// "(T) -> T" (or "(T, T) -> T" for "Atan2" and "Pow"): the maths function's
  /// LLVM intrinsic, then the float check of its result (with
  /// "[binary.codegen] float_checks"): a NaN is invalid, an infinity at a pole
  /// ("log(0)", "pow(0, -1)") division by zero, any other overflow.
  auto SimpleCheckedFloatMath(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, FloatMathFn fn) -> void;

  /// "(T, T) -> (T, T)": the full product at twice the width, as its
  /// (low, high) halves; signed or unsigned per "is_signed".
  auto SimpleWideMul(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, bool is_signed) -> void;

  /// "[cmp lanes](&NonNull[U8], (U8,) USize) -> U64": a bit per byte of
  /// the "lanes" bytes read, set where it equals the byte ("match_byte")
  /// or has its top bit set.
  auto SimpleBytesMask(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, bool match_byte) -> void;

  /// "[T, cmp locality](&NonNull[T], USize) -> Void": llvm's "prefetch"
  /// for a read or "for_write".
  auto SimplePrefetch(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, bool for_write) -> void;

  /// "(T) -> T": call a one-operand LLVM intrinsic directly (e.g. "llvm.sqrt")
  /// and return its result.
  auto SimpleUnaryIntrinsicCall(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty,
    llvm::Intrinsic::IndependentIntrinsics intrinsic) -> void;

  /// "(value: T) -> U32": count bits with "llvm.ctlz", "cttz" or "ctpop", in
  /// the operand's width. Zero is never poison: it has the width's worth of
  /// leading or trailing zeros.
  auto SimpleBitCount(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty,
    llvm::Intrinsic::IndependentIntrinsics intrinsic) -> void;

  /// "(hi: T, lo: T, by: U) -> T": "llvm.fshl" or "fshr", the distance
  /// converted to "T" (it is taken modulo the width, so a rotate is "hi" and
  /// "lo" the same value).
  auto SimpleFunnelShift(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty,
    llvm::Intrinsic::IndependentIntrinsics intrinsic) -> void;

  /// "(T) -> T", ignoring the argument entirely: always return the given
  /// (already-computed) constant value. Used for every "zero-arg" builtin
  /// (neg_one/zero/one/two/min_val/max_val/...) - S++ still synthesizes a dummy
  /// one-argument signature for these regardless of true arity, matching every
  /// other builder here.
  auto SimpleGetValue(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, llvm::Value *val) -> void;

  /// =========================================================================
  /// Layer 2b: coroutine-specific shared helpers (still "one shape, many
  /// callers", just not enum-driven since each is only reused by a forwards/
  /// backwards pair rather than a whole family of operations).
  /// ========================================================================

  /// Shared codegen for a coroutine that hands out the elements of a
  /// fixed-size, inline array one at a time, moving each element out via a
  /// "gen"-style suspend/resume point. The array's length is a compile-time
  /// constant, so this unrolls into one yield per element instead of a runtime
  /// loop. Destroyed part-way, the frame drops the elements not yet yielded.
  auto SimpleCoroIter(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, bool reverse) -> void;

  /// Shared codegen for a coroutine that hands out the elements of a
  /// dynamically-sized view one at a time, using a loop and counter strategy.
  auto SimpleCoroViewIter(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, bool reverse, bool borrow) -> void;

  /// Shared logic for the two NonNull forwarding calls, to &T and &mut T - in
  /// S++ they are different but in LLVM it's the same pointer technique. Todo:
  /// different attributes/flags?
  auto SimpleCoroNonNullFwd(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx) -> void;

  /// "std::dynamic::narrow_ref"/"narrow_mut": "cor [Derived: Base, Base](w:
  /// &dyn Base) -> GenOnce[&Derived]", the data pointer, unchecked.
  auto SimpleCoroDynNarrow(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx) -> void;

  /// "std::dynamic::is_exactly": "[Derived: Base, Base](w: &dyn Base) ->
  /// Bool", the vtable compared with "Derived"'s for "dyn Base".
  auto StdDynamicIsExactly(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;

  /// "std::dynamic::narrow_pointer": "[Derived: Base, Base](p: NonNull[dyn
  /// Base]) -> NonNull[Derived]", the data pointer, unchecked.
  auto StdDynamicNarrowPointer(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;

  /// Shared forwarding for providing a forwarding call to a "View" of a
  /// collection, (vector, array, etc). Again, the two forwarding calls for any
  /// collections will share this. This is the core of the following two
  /// functions.
  auto SimpleCoroContiguousFwd(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Value *data,
    llvm::Value *length) -> void;

  /// The array wrapper of the above lowering codegen for the contiguous view
  /// forwarding.
  auto SimpleCoroArrayFwd(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx) -> void;

  /// The vector wrapper of the above lowering codegen for the contiguous view
  /// forwarding.
  auto SimpleCoroVectorFwd(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx) -> void;

  /// Shared codegen for indexing a view, based on an index. It does the
  /// (provably-safe) pointer math and GEPs the element from the pointer/length.
  auto SimpleCoroViewIndex(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx) -> void;

  /// Shared codegen for slicing a view, based on two bounds. It does the
  /// (provably-safe) pointer math and GEPs the slice from the pointer/length.
  auto SimpleCoroViewSlice(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx) -> void;

  /// =========================================================================
  /// Layer 3: the builtins with a lowering of their own. One that is a single
  /// call to a Layer 2 builder is bound to it in "builtins.cpp" instead.
  /// =========================================================================

  auto StdArrayNew(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNumFloatNegOne(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNumFloatZero(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNumFloatOne(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNumIntNegOne(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNumIntZero(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNumIntOne(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNumIntTwo(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdIntrinsicsMinVal(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdIntrinsicsMaxVal(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdIntrinsicsFminVal(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdIntrinsicsFmaxVal(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;

  auto StdIntrinsicsSshlSaturating(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdIntrinsicsUshlSaturating(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;

  auto StdIntrinsicsBswap(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdDebugBreakpointInternal(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;

  auto StdIntrinsicsScmp(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdIntrinsicsUcmp(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;

  auto StdIntrinsicsFpclass(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;

  auto StdGeneratorSend(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdGeneratorDrop(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdGeneratorOnceSend(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;

  auto StdFunctionFunMovDrop(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdCffiCClosureFrom(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNonNullRead(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNonNullWrite(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNonNullRaw(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNonNullEraseType(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNonNullCast(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto SimpleNonNullOffsetBytes(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, bool backwards) -> void;
  /// "(&NonNull[T]) -> USize": the size (or the alignment, "align") of
  /// the value pointed at: "T"'s, or for a "dyn" type the vtable's.
  auto SimpleNonNullPointeeLayout(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty, bool align) -> void;
  /// "(NonNull[T]) -> Void": destroy the value pointed at, leaving its
  /// storage: "T"'s destruction, or for a "dyn" type the vtable's
  /// drop helper's.
  auto StdNonNullDropPointee(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNonNullFromPtrInner(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNonNullFromMut(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdNonNullDangling(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdPtrNull(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdPtrIsNull(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdPtrAddr(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;

  auto StdVolRead(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdVolWrite(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdVolReplace(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;

  auto StdRawBufTakeAt(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdRawBufPlaceAt(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdRawBufShift(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdRawBufClearRange(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;

  auto StdMemOpsSizeOf(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdMemOpsAlignOf(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdMemOpsNeedsDrop(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdMemOpsSizeOfVal(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdMemOpsAlignOfVal(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdMemOpsReplace(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdMemOpsTransmute(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdMemOpsSwap(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdMemOpsMemCopy(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdMemOpsMemSet(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdIntrinsicsLoadUnaligned(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdIntrinsicsStoreUnaligned(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdMemOpsDrop(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;

  auto StdHintsBlackBox(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdHintsBranch(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdHintsExpect(
    Vec<llvm::Value*> const &args, LlvmCtx *ctx, bool expected) -> llvm::Value*;
  auto StdHintsColdPath(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdHintsColdPathMarker(
    Vec<llvm::Value*> const &args, LlvmCtx *ctx) -> llvm::Value*;

  auto StdThreadingAtomicIsLockFree(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdThreadingAtomicFenceInner(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdThreadingAtomicLoadInner(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdThreadingAtomicStoreInner(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdThreadingAtomicCompexInner(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdThreadingAtomicCompexWeakInner(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
  auto StdThreadingAtomicFetchNot(
    SPP_LLVM_FUNC_INFO, LlvmCtx *ctx, llvm::Type *ty) -> void;
}

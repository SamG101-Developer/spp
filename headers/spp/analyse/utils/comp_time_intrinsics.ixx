module;
#include <spp/macros.hpp>

export module spp.analyse.utils.comp_time_intrinsics;
import spp.analyse.scopes.comp_key;
import spp.asts.meta.compiler_meta_data;
import spp.lex.tokens;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct BooleanLiteralAst);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct FloatLiteralAst);
use(spp::asts, struct IdentifierAst);
use(spp::asts, struct IntegerLiteralAst);

use_alias(spp::asts::meta, CompTimeCallArgs);

namespace spp {
  /// An argument as the intrinsic's parameter type. Analysis
  /// has checked the call, so any other kind is an internal
  /// compiler error ("As").
  template <typename Param, typename Arg>
  auto ArgAs(Arg &arg) -> std::remove_reference_t<Param>& {
    return *arg.template As<std::remove_cvref_t<Param>>();
  }
}

namespace spp::analyse::utils::comp_time_intrinsics {
  /// What a comp-time builtin may read beyond its arguments: the call's type
  /// arguments (what "Self" stands for at the call follows them) and comp
  /// arguments, and the scope manager and metadata it is folded with. No
  /// builtin reads the comp arguments yet; they are kept for one that will.
  SPP_EXP_CLS struct CompTimeCtx {
    ScopeManager *Sm = nullptr;
    asts::meta::CompilerMetaData *Meta = nullptr;
    decltype(asts::meta::CompTimeCallArgs::GnTypeArgs) GnTypeArgs;
    decltype(asts::meta::CompTimeCallArgs::GnCompArgs) GnCompArgs;
  };

  /// A builtin's comp-time function, kept in the builtins' table: the call's context is passed to each call, not
  /// stored, so the table holds nothing of any one call.
  SPP_EXP_CLS struct CompTimeFn {
    virtual ~CompTimeFn() = default;

    virtual auto Invoke(
      CompTimeCtx const &ctx, Vec<Unique<ExpressionAst>> &args)
      -> Unique<ExpressionAst> = 0;
  };

  /// A builtin's comp-time function, given its arguments as its parameters'
  /// literal types, after the "CompTimeCtx" when it takes one ("WithCtx").
  MSVC_DEVCOM_11179620_TEMPLATE_USING_DECL
  SPP_EXP_CLS template <bool WithCtx, typename Ret, typename... Args>
  struct CompTimeFnImpl final : CompTimeFn {
    using FnPtr = std::conditional_t<
      WithCtx, Ret(*)(CompTimeCtx const &, Args...), Ret(*)(Args...)>;
    FnPtr fn;

    explicit CompTimeFnImpl(FnPtr f) : fn(f) {
    }

    auto Invoke(
      CompTimeCtx const &ctx, Vec<Unique<asts::ExpressionAst>> &args)
      -> Unique<asts::ExpressionAst> override {
      return _InvokeImpl(ctx, args, std::index_sequence_for<Args...>{});
    }

  private:
    template <std::size_t... I>
    auto _InvokeImpl(
      [[maybe_unused]] CompTimeCtx const &ctx, Vec<Unique<asts::ExpressionAst>> &args,
      std::index_sequence<I...>)
      -> Unique<asts::ExpressionAst> {
      const auto call = [&] {
        if constexpr (WithCtx) { return fn(ctx, ArgAs<Args>(*args[I])...); }
        else { return fn(ArgAs<Args>(*args[I])...); }
      };
      if constexpr (std::is_void_v<Ret>) {
        call();
        return nullptr;
      }
      else { return call(); }
    }
  };

  /// Where the comp-time value "value" holds a part: the element at "index" of
  /// a tuple or an array (any one of a repeated array's is its one element), or
  /// the field "name" of an object. Null if it has no such part.
  SPP_EXP_FUN auto CompTimePart(
    ExpressionAst &value, IdentifierAst const &name, std::size_t index) -> Unique<ExpressionAst>*;

  /// Give the variable, or the part of one, that "place" names a new comp-time
  /// value: an assignment, or a "&mut" argument once the call is over. Any
  /// other place is E77.
  SPP_EXP_FUN auto AssignCompTime(
    ExpressionAst const &place, Unique<ExpressionAst> &&value, ScopeManager const &sm) -> void;

  SPP_EXP_FUN template <typename Ret, typename... Args>
  auto MakeCompTimeFn(Ret (*fn)(Args...)) -> Unique<CompTimeFn> {
    return MakeUnique<CompTimeFnImpl<false, Ret, Args...>>(fn);
  }

  SPP_EXP_FUN template <typename Ret, typename... Args>
  auto MakeCompTimeFn(Ret (*fn)(CompTimeCtx const &, Args...)) -> Unique<CompTimeFn> {
    return MakeUnique<CompTimeFnImpl<true, Ret, Args...>>(fn);
  }

  /// An "_assign" builtin's comp-time function: "op", the plain operation's,
  /// with its result written into the first argument (the "&mut" operand,
  /// which goes back to the place it came from). It yields nothing.
  SPP_EXP_FUN auto Assigning(Unique<CompTimeFn> op) -> Unique<CompTimeFn>;

  /// Whether a divisor is zero: an integer or float literal, as "/" and "%"
  /// cannot fold over.
  SPP_EXP_FUN auto IsZeroDivisor(ExpressionAst const &divisor) -> bool;

  /// The literal suffix of a sized number type ("s32", "f64"), from its own "w" and "signed" bindings; empty for a
  /// symbol that is none.
  SPP_EXP_FUN auto SizedNumericLiteralTypeName(Opt<scopes::TypeSymbol const&> sym) -> Str;

  /// Whether a shift amount is as wide as the type it shifts, or wider: a shift
  /// cannot fold over one.
  SPP_EXP_FUN auto IsShiftTooWide(
    IntegerLiteralAst const &value, IntegerLiteralAst const &amount) -> bool;

  /// A literal's value key, which "A[1 + 2]" and "A[3]" both key as: one value however it is spelled ("0x10_uz" and
  /// "16_uz"), a float as its value in its type's format. None for a float its type cannot hold (an infinity, a NaN),
  /// or anything but a literal.
  SPP_EXP_FUN auto ValueKeyOf(
    ExpressionAst const &lit) -> Opt<scopes::CompKey>;

  /// The key of the zero of a sized number or "Bool" ("U32()"), as its literal's; none for any other type.
  SPP_EXP_FUN auto ZeroKeyOf(
    scopes::TypeRef const &type, scopes::Scope const &scope) -> Opt<scopes::CompKey>;

  /// A value key as the literal it is; null for any other part.
  SPP_EXP_FUN auto LiteralOf(
    scopes::CompKey const &key) -> Unique<ExpressionAst>;

  /// Fold a binary operator over two literal operands as its std method does: "+" over integers is "add", whose body
  /// calls "std::intrinsics::sadd" or "uadd", which fold by "StdIntrinsicsAdd". "and" and "or" are the language's own,
  /// not methods. Null when the operator has no intrinsic over those operands, or the intrinsic cannot fold them (a
  /// zero divisor, a shift too wide), so a comp key and a folded call agree on every value.
  SPP_EXP_FUN auto FoldBinaryOp(
    spp::lex::SppTokenType op, ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<ExpressionAst>;

  SPP_EXP_FUN auto StdIntrinsicsAdd(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsSub(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsMul(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsDiv(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsRem(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsSneg(
    IntegerLiteralAst const &val) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsBitShl(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsBitShr(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsBitAShr(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsBitIor(
    ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<ExpressionAst>;

  SPP_EXP_FUN auto StdIntrinsicsBitAnd(
    ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<ExpressionAst>;

  SPP_EXP_FUN auto StdIntrinsicsBitXor(
    ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<ExpressionAst>;

  SPP_EXP_FUN auto StdIntrinsicsBitNot(
    ExpressionAst const &val) -> Unique<ExpressionAst>;

  SPP_EXP_FUN auto StdIntrinsicsEq(
    ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsOeq(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsNe(
    ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsUne(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsLt(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsOlt(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsLe(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsOle(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsGt(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsOgt(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsGe(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsOge(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsMaxVal(
    CompTimeCtx const &ctx) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsMinVal(
    CompTimeCtx const &ctx) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsMax(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsMin(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsCmp(
    IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFadd(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFsub(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFmul(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFdiv(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFrem(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFneg(
    FloatLiteralAst const &val) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFabs(
    FloatLiteralAst const &val) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFmaxVal(
    CompTimeCtx const &ctx) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFminVal(
    CompTimeCtx const &ctx) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFmax(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFmin(
    FloatLiteralAst const &lhs, FloatLiteralAst const &rhs) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFfloor(
    FloatLiteralAst const &val) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFceil(
    FloatLiteralAst const &val) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFtrunc(
    FloatLiteralAst const &val) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFround(
    FloatLiteralAst const &val) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdIntrinsicsFroundEven(
    FloatLiteralAst const &val) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdNumFloatNegOne(
    CompTimeCtx const &ctx) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdNumFloatZero(
    CompTimeCtx const &ctx) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdNumFloatOne(
    CompTimeCtx const &ctx) -> Unique<FloatLiteralAst>;

  SPP_EXP_FUN auto StdNumIntNegOne(
    CompTimeCtx const &ctx) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdNumIntZero(
    CompTimeCtx const &ctx) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdNumIntOne(
    CompTimeCtx const &ctx) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdNumIntTwo(
    CompTimeCtx const &ctx) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdMemOpsSizeOf(
    CompTimeCtx const &ctx) -> Unique<IntegerLiteralAst>;

  SPP_EXP_FUN auto StdHintsBranch(
    BooleanLiteralAst const &condition) -> Unique<BooleanLiteralAst>;

  SPP_EXP_FUN auto StdHintsColdPath() -> void;

  SPP_EXP_FUN auto StdMemOpsAlignOf(
    CompTimeCtx const &ctx) -> Unique<IntegerLiteralAst>;
}

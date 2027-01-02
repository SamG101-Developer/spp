module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.comp_time_intrinsics;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.comp_key;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.type_predicates;
import spp.asts.array_literal_explicit_elements_ast;
import spp.asts.array_literal_repeated_element_ast;
import spp.asts.ast;
import spp.asts.boolean_literal_ast;
import spp.asts.expression_ast;
import spp.asts.float_literal_ast;
import spp.asts.identifier_ast;
import spp.asts.integer_literal_ast;
import spp.asts.object_initializer_argument_ast;
import spp.asts.object_initializer_argument_group_ast;
import spp.asts.object_initializer_ast;
import spp.asts.postfix_expression_ast;
import spp.asts.postfix_expression_operator_ast;
import spp.asts.postfix_expression_operator_runtime_member_access_ast;
import spp.asts.tuple_literal_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_size;
import spp.codegen.llvm_target;
import spp.lex.tokens;
import spp.utils.ice;
import spp.utils.numbers;
import spp.utils.strings;
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeSymbol);
use_alias(spp::asts, ArrayLiteralExplicitElementsAst);
use_alias(spp::asts, ArrayLiteralRepeatedElementAst);
use_alias(spp::asts, BooleanLiteralAst);
use_alias(spp::asts, ExpressionAst);
use_alias(spp::asts, FloatLiteralAst);
use_alias(spp::asts, IdentifierAst);
use_alias(spp::asts, IntegerLiteralAst);
use_alias(spp::asts, ObjectInitializerAst);
use_alias(spp::asts, PostfixExpressionAst);
use_alias(spp::asts, PostfixExpressionOperatorRuntimeMemberAccessAst);
use_alias(spp::asts, TupleLiteralAst);
use_alias(spp::asts::meta, CompTimeCallArgs);
use_alias(spp::lex, SppTokenType);

namespace spp::analyse::utils::comp_time_intrinsics {
  namespace {
    /// "Assigning"'s function: the operation's, its result written into the first argument.
    struct AssigningFn final : CompTimeFn {
      Unique<CompTimeFn> Op;

      explicit AssigningFn(Unique<CompTimeFn> op) : Op(std::move(op)) {}

      auto Invoke(CompTimeCtx const &ctx, Vec<Unique<ExpressionAst>> &args) -> Unique<ExpressionAst> override {
        args[0] = Op->Invoke(ctx, args);
        return nullptr;
      }
    };
  }

  using Int = IntegerLiteralAst;
  using Flt = FloatLiteralAst;
  using Any = ExpressionAst;

  namespace {
    /// An operator, and the intrinsic each kind of operand folds
    /// it by - what std's method for it calls ("S32::add" calls
    /// "sadd", "F32::ne" calls "one"); null where there is none.
    struct BinaryOp {
      SppTokenType Op;
      Unique<ExpressionAst> (*Int)(ExpressionAst const &, ExpressionAst const &);
      Unique<ExpressionAst> (*Float)(ExpressionAst const &, ExpressionAst const &);
      Unique<ExpressionAst> (*Bool)(ExpressionAst const &, ExpressionAst const &);
    };
  }

  /// Comp-time float arithmetic rounds as run-time arithmetic
  /// does: to nearest, ties to even.
  static constexpr auto kNearest = llvm::APFloat::rmNearestTiesToEven;

  /// "op" over two integer literals of one type, as the language does it ("utils::numbers::IntegerOp"): a result the
  /// type cannot hold is a literal of its exact text, which "ValidateBounds" rejects.
  template <typename Op>
  static auto Arith(IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs, Op op) -> Unique<IntegerLiteralAst>;

  /// "op" over two float literals of one type, applied in place to a copy of "lhs": "APFloat" works in the type's
  /// format and rounds as at run time itself, an overflow being an infinity, which "ValidateBounds" rejects.
  template <typename Op>
  static auto FloatArith(FloatLiteralAst const &lhs, FloatLiteralAst const &rhs, Op op) -> Unique<FloatLiteralAst>;

  /// Two integer literals of one type compared, as its signedness reads them.
  static auto Compare(IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Ordering;

  /// "op" over two "Bool"s, which std's "Bool::bit_ior" and the others call the intrinsic for, or two integers,
  /// exactly: "|=", "&=" and "^=" mean one thing on both ("^" on two "Bool"s is "!=").
  template <typename Op>
  static auto Bitwise(ExpressionAst const &lhs, ExpressionAst const &rhs, Op op) -> Unique<ExpressionAst>;

  /// Whether two "Bool"s, or two integers, are equal, as "equal" asks ("Eq" or "Ne").
  static auto Equality(ExpressionAst const &lhs, ExpressionAst const &rhs, bool equal) -> Unique<BooleanLiteralAst>;

  static auto SizedNumericLiteralTypeNameOrError(
    CompTimeCtx const &ctx, bool is_float) -> Str;

  /// "value" as a "Self": the type the method was called on, its only type
  /// argument ("S32::zero()").
  static auto IntOf(
    CompTimeCtx const &ctx, std::int64_t value) -> Unique<IntegerLiteralAst>;

  static auto FloatOf(
    CompTimeCtx const &ctx, std::int64_t value) -> Unique<FloatLiteralAst>;

  /// The lowest or highest value the type argument can represent (a float's
  /// largest finite one, negated for the lowest).
  static auto IntLimit(
    CompTimeCtx const &ctx, bool max) -> Unique<IntegerLiteralAst>;

  static auto FloatLimit(
    CompTimeCtx const &ctx, bool max) -> Unique<FloatLiteralAst>;

  /// An intrinsic over two literals of one kind, read as the expressions a fold has.
  template <typename Lit, auto Fn>
  static auto Over(ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<ExpressionAst>;

  /// ">>" over two integers is what std's "BitShr" is for the
  /// left one's type: arithmetic for a signed type, logical for
  /// an unsigned one.
  static auto ShiftRightOfType(ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<ExpressionAst>;

  static constexpr auto kBinaryOps = std::to_array<BinaryOp>({
    {SppTokenType::TK_ADD, Over<Int, StdIntrinsicsAdd>, Over<Flt, StdIntrinsicsFadd>, nullptr},
    {SppTokenType::TK_SUB, Over<Int, StdIntrinsicsSub>, Over<Flt, StdIntrinsicsFsub>, nullptr},
    {SppTokenType::TK_MUL, Over<Int, StdIntrinsicsMul>, Over<Flt, StdIntrinsicsFmul>, nullptr},
    {SppTokenType::TK_DIV, Over<Int, StdIntrinsicsDiv>, Over<Flt, StdIntrinsicsFdiv>, nullptr},
    {SppTokenType::TK_REM, Over<Int, StdIntrinsicsRem>, Over<Flt, StdIntrinsicsFrem>, nullptr},
    {SppTokenType::TK_BIT_SHL, Over<Int, StdIntrinsicsBitShl>, nullptr, nullptr},
    {SppTokenType::TK_BIT_SHR, ShiftRightOfType, nullptr, nullptr},
    {SppTokenType::TK_BIT_IOR, Over<Any, StdIntrinsicsBitIor>, nullptr, Over<Any, StdIntrinsicsBitIor>},
    {SppTokenType::TK_BIT_AND, Over<Any, StdIntrinsicsBitAnd>, nullptr, Over<Any, StdIntrinsicsBitAnd>},
    {SppTokenType::TK_BIT_XOR, Over<Any, StdIntrinsicsBitXor>, nullptr, Over<Any, StdIntrinsicsBitXor>},
    {SppTokenType::TK_EQ, Over<Any, StdIntrinsicsEq>, Over<Flt, StdIntrinsicsOeq>, Over<Any, StdIntrinsicsEq>},
    {SppTokenType::TK_NE, Over<Any, StdIntrinsicsNe>, Over<Flt, StdIntrinsicsUne>, Over<Any, StdIntrinsicsNe>},
    {SppTokenType::TK_LT, Over<Int, StdIntrinsicsLt>, Over<Flt, StdIntrinsicsOlt>, nullptr},
    {SppTokenType::TK_LE, Over<Int, StdIntrinsicsLe>, Over<Flt, StdIntrinsicsOle>, nullptr},
    {SppTokenType::TK_GT, Over<Int, StdIntrinsicsGt>, Over<Flt, StdIntrinsicsOgt>, nullptr},
    {SppTokenType::TK_GE, Over<Int, StdIntrinsicsGe>, Over<Flt, StdIntrinsicsOge>, nullptr},
    // "and" and "or" are built in, short-circuiting, so no intrinsic folds them; over two values, they are "&", "|".
    {SppTokenType::KW_AND, nullptr, nullptr, Over<Any, StdIntrinsicsBitAnd>},
    {SppTokenType::KW_OR, nullptr, nullptr, Over<Any, StdIntrinsicsBitIor>},
  });
}

auto spp::analyse::utils::comp_time_intrinsics::SizedNumericLiteralTypeName(Opt<TypeSymbol const&> sym) -> Str {
  // The width and signedness are the sized type's own bindings of "w" and "signed", read from the instantiation as
  // its type arguments would be - not parsed out of how its name happens to be written.
  if (not sym.has_value()) { return Str(); }
  const auto width_val = scopes::U64Of(sym->CompArgId("w"));
  if (not width_val.has_value()) { return Str(); }
  const auto width = std::to_string(*width_val);

  // A floating-point type has a width and nothing else; an integer one also says whether it is signed.
  const auto signed_id = sym->CompArgId("signed");
  if (signed_id == nullptr) { return "f" + width; }
  auto const *const signed_val = signed_id->AsBool();
  const auto is_signed = signed_val != nullptr and *signed_val;
  return (is_signed ? "s" : "u") + width;
}

auto spp::analyse::utils::comp_time_intrinsics::SizedNumericLiteralTypeNameOrError(
  CompTimeCtx const &ctx, const bool is_float) -> Str {
  auto const &types = ctx.GnTypeArgs;
  // Get the type suffix for this integer or float
  // type, and check that it is known.
  SPP_ASSERT(not types.empty());
  const auto name = SizedNumericLiteralTypeName(FromPtr(types[0]->Symbol));
  auto const *const number = spp::utils::numbers::SuffixToType(name);
  const auto known = number != nullptr and number->IsFloat == is_float;

  // Every width the language has a sized number type for has
  // bounds ("utils::numbers"); one without is a compiler bug.
  if (not known) {
    SPP_ASSERT(types[0]->Symbol != nullptr);
    const auto type = types[0]->Symbol->FqName();
    Ice(*type, *ctx.Sm->CurrentScope, "no numeric bounds for this type");
  }
  return name;
}

auto spp::analyse::utils::comp_time_intrinsics::IntOf(
  CompTimeCtx const &ctx, const std::int64_t value) -> Unique<IntegerLiteralAst> {
  const auto name = SizedNumericLiteralTypeNameOrError(ctx, false);
  return IntegerLiteralAst::FromApVal(spp::utils::numbers::IntToApInt(value, name), name);
}

auto spp::analyse::utils::comp_time_intrinsics::FloatOf(
  CompTimeCtx const &ctx, const std::int64_t value) -> Unique<FloatLiteralAst> {
  const auto name = SizedNumericLiteralTypeNameOrError(ctx, true);
  return FloatLiteralAst::FromApVal(spp::utils::numbers::IntToApFloat(value, name), name);
}

auto spp::analyse::utils::comp_time_intrinsics::IntLimit(
  CompTimeCtx const &ctx, const bool max) -> Unique<IntegerLiteralAst> {
  const auto name = SizedNumericLiteralTypeNameOrError(ctx, false);
  const auto [lo, hi] = spp::utils::numbers::IntegerBounds(name);
  return IntegerLiteralAst::FromApVal(max ? hi : lo, name);
}

auto spp::analyse::utils::comp_time_intrinsics::FloatLimit(
  CompTimeCtx const &ctx, const bool max) -> Unique<FloatLiteralAst> {
  const auto name = SizedNumericLiteralTypeNameOrError(ctx, true);
  const auto [lo, hi] = spp::utils::numbers::FloatBounds(name);
  return FloatLiteralAst::FromApVal(max ? hi : lo, name);
}

template <typename Lit, auto Fn>
auto spp::analyse::utils::comp_time_intrinsics::Over(ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<ExpressionAst> {
  return Fn(*lhs.As<Lit>(), *rhs.As<Lit>());
}

auto spp::analyse::utils::comp_time_intrinsics::ShiftRightOfType(ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<ExpressionAst> {
  auto const &l = *lhs.As<IntegerLiteralAst>();
  auto const &r = *rhs.As<IntegerLiteralAst>();
  auto const *const number = spp::utils::numbers::SuffixToType(l.TypeOrDefault());
  const auto is_signed = number != nullptr and not number->IsFloat and number->IsSigned;
  if (is_signed) { return StdIntrinsicsBitAShr(l, r); }
  return StdIntrinsicsBitShr(l, r);
}

auto spp::analyse::utils::comp_time_intrinsics::CompTimePart(
  ExpressionAst &value, IdentifierAst const &name, const std::size_t index) -> Unique<ExpressionAst>* {
  const auto elem_of = [index](Vec<Unique<ExpressionAst>> &elems) {
    return index < elems.size() ? &elems[index] : nullptr;
  };
  if (const auto tup = value.To<TupleLiteralAst>(); tup != nullptr) { return elem_of(tup->Elems); }
  if (const auto arr = value.To<ArrayLiteralExplicitElementsAst>(); arr != nullptr) { return elem_of(arr->Elems); }
  if (const auto rep = value.To<ArrayLiteralRepeatedElementAst>(); rep != nullptr) {
    return index < rep->Count() ? &rep->Elem : nullptr;
  }

  const auto obj = value.To<ObjectInitializerAst>();
  if (obj == nullptr) { return nullptr; }
  const auto arg = genex::find_if(obj->ArgGroup->Args, [&](auto const &a) {
    return a->Name != nullptr and *a->Name == name;
  });
  return arg != obj->ArgGroup->Args.end() ? &(*arg)->Val : nullptr;
}

auto spp::analyse::utils::comp_time_intrinsics::AssignCompTime(
  ExpressionAst const &place, Unique<ExpressionAst> &&value, ScopeManager const &sm) -> void {
  IMPORT_UTILS;

  // The steps from the variable to the place, outermost last.
  auto steps = Vec<PostfixExpressionOperatorRuntimeMemberAccessAst const*>();
  auto root = asts::Unparenthesised(place);
  while (const auto postfix = root->To<PostfixExpressionAst>()) {
    const auto step = postfix->Op->To<PostfixExpressionOperatorRuntimeMemberAccessAst>();
    if (step == nullptr) { break; }
    steps.push_back(step);
    root = asts::Unparenthesised(*postfix->Lhs);
  }

  const auto id = root->To<IdentifierAst>();
  const auto sym = id != nullptr ? sm.CurrentScope->FindVarSymbol(FromPtr(id)) : nullptr;
  RaiseIf<SppInvalidCompTimeOperationError>(sym == nullptr, ERR_ARGS(place));
  if (steps.empty()) {
    sym->CompTimeValue = std::move(value);
    return;
  }

  // One element of a repeated array is about to differ from the others, so it
  // is written out first.
  const auto writable = [](auto &slot) -> ExpressionAst& {
    if (const auto rep = slot->template To<ArrayLiteralRepeatedElementAst>(); rep != nullptr) {
      slot = rep->WrittenOut();
    }
    return *slot;
  };

  // Walk from the variable's value, made its own, down to the part.
  RaiseIf<SppInvalidCompTimeOperationError>(sym->OwnCompTimeValue() == nullptr, ERR_ARGS(place));
  auto *within = &writable(sym->CompTimeValue);
  auto *part = static_cast<Unique<ExpressionAst>*>(nullptr);
  for (const auto step : steps | genex::views::reverse) {
    if (part != nullptr) { within = &writable(*part); }
    part = CompTimePart(*within, *step->Name, step->ElementIndex().value_or(0));
    RaiseIf<SppInvalidCompTimeOperationError>(part == nullptr, ERR_ARGS(place));
  }
  *part = std::move(value);
}

template <typename Op>
auto spp::analyse::utils::comp_time_intrinsics::Arith(
  IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs, Op op) -> Unique<IntegerLiteralAst> {
  const auto type = lhs.TypeOrDefault();
  return IntegerLiteralAst::FromApVal(spp::utils::numbers::IntegerOp(lhs.ApVal(), rhs.ApVal(), type, op), lhs.Type);
}

template <typename Op>
auto spp::analyse::utils::comp_time_intrinsics::FloatArith(
  FloatLiteralAst const &lhs, FloatLiteralAst const &rhs, Op op) -> Unique<FloatLiteralAst> {
  auto value = lhs.ApVal();
  op(value, rhs.ApVal());
  return FloatLiteralAst::FromApVal(value, lhs.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::Compare(
  IntegerLiteralAst const &lhs, IntegerLiteralAst const &rhs) -> Ordering {
  return spp::utils::numbers::CompareIntegers(lhs.ApVal(), rhs.ApVal(), lhs.TypeOrDefault());
}

template <typename Op>
auto spp::analyse::utils::comp_time_intrinsics::Bitwise(
  ExpressionAst const &lhs, ExpressionAst const &rhs, Op op) -> Unique<ExpressionAst> {
  if (const auto l = lhs.To<BooleanLiteralAst>(); l != nullptr) {
    return BooleanLiteralAst::FromCppVal(op(l->CppVal(), rhs.As<BooleanLiteralAst>()->CppVal()));
  }
  auto const &l = *lhs.As<IntegerLiteralAst>();
  return IntegerLiteralAst::FromApVal(op(l.ApVal(), rhs.As<IntegerLiteralAst>()->ApVal()), l.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::Equality(
  ExpressionAst const &lhs, ExpressionAst const &rhs, const bool equal) -> Unique<BooleanLiteralAst> {
  const auto l = lhs.To<BooleanLiteralAst>();
  const auto same = l != nullptr
    ? l->CppVal() == rhs.As<BooleanLiteralAst>()->CppVal()
    : std::is_eq(Compare(*lhs.As<IntegerLiteralAst>(), *rhs.As<IntegerLiteralAst>()));
  return BooleanLiteralAst::FromCppVal(same == equal);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsAdd(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<IntegerLiteralAst> {
  // Perform addition on two integer literals.
  return Arith(lhs, rhs, [](auto const &a, auto const &b) { return a + b; });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsSub(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<IntegerLiteralAst> {
  // Perform subtraction on two integer literals.
  return Arith(lhs, rhs, [](auto const &a, auto const &b) { return a - b; });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsMul(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<IntegerLiteralAst> {
  // Perform multiplication on two integer literals.
  return Arith(lhs, rhs, [](auto const &a, auto const &b) { return a * b; });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsDiv(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<IntegerLiteralAst> {
  // Perform division on two integer literals ("sdiv" is right for both signednesses, extended: "IntegerOp").
  return Arith(lhs, rhs, [](auto const &a, auto const &b) { return a.sdiv(b); });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsRem(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<IntegerLiteralAst> {
  // Perform remainder on two integer literals ("srem" is right for both signednesses, extended: "IntegerOp").
  return Arith(lhs, rhs, [](auto const &a, auto const &b) { return a.srem(b); });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsSneg(
  IntegerLiteralAst const &val)
  -> Unique<IntegerLiteralAst> {
  // Perform signed negation on an integer literal, as "0 - val": the most negative value has no negation to be.
  const auto zero = llvm::APInt(val.ApVal().getBitWidth(), 0);
  const auto type = val.TypeOrDefault();
  return IntegerLiteralAst::FromApVal(
    spp::utils::numbers::IntegerOp(zero, val.ApVal(), type, [](auto const &a, auto const &b) { return a - b; }), val.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsBitShl(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<IntegerLiteralAst> {
  // Perform bitwise left shift on two integer literals. S++ forces U32 too (safe). In the type's width, as the
  // run-time "shl" is: the bits shifted past the top are lost.
  const auto count = rhs.CppVal<std::uint32_t>();
  return IntegerLiteralAst::FromApVal(
    spp::utils::numbers::ShiftLeftLogical(lhs.ApVal(), count), lhs.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsBitShr(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<IntegerLiteralAst> {
  // Perform bitwise right shift on two integer literals. S++ forces U32 too (safe). Logical, in the type's width, as
  // the run-time "lshr" is: a negative value's sign bit moves down too.
  const auto count = rhs.CppVal<std::uint32_t>();
  return IntegerLiteralAst::FromApVal(
    spp::utils::numbers::ShiftRightLogical(lhs.ApVal(), count), lhs.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsBitAShr(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<IntegerLiteralAst> {
  // Perform arithmetic right shift on two integer literals. In the type's width, as the run-time "ashr" is: the top
  // bit is copied in, so a negative value stays negative.
  const auto count = rhs.CppVal<std::uint32_t>();
  return IntegerLiteralAst::FromApVal(
    spp::utils::numbers::ShiftRightArithmetic(lhs.ApVal(), count), lhs.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsBitIor(
  ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<ExpressionAst> {
  return Bitwise(lhs, rhs, [](auto a, auto const &b) { return a |= b; });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsBitAnd(
  ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<ExpressionAst> {
  return Bitwise(lhs, rhs, [](auto a, auto const &b) { return a &= b; });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsBitXor(
  ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<ExpressionAst> {
  return Bitwise(lhs, rhs, [](auto a, auto const &b) { return a ^= b; });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsBitNot(
  ExpressionAst const &val)
  -> Unique<ExpressionAst> {
  // Perform bitwise NOT on a "Bool" (its "not"), or on an integer
  // literal: every bit of its type's width flipped ("~15_u32" is
  // 2^32 - 16; "~15_s32" is -16).
  if (const auto b = val.To<BooleanLiteralAst>(); b != nullptr) {
    return BooleanLiteralAst::FromCppVal(not b->CppVal());
  }
  auto const &i = *val.As<IntegerLiteralAst>();
  auto inverted = i.ApVal();
  inverted.flipAllBits();
  return IntegerLiteralAst::FromApVal(inverted, i.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsEq(
  ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<BooleanLiteralAst> {
  return Equality(lhs, rhs, true);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsOeq(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<BooleanLiteralAst> {
  // Perform ordered equality comparison on two float literals, on their values in
  // their type's format, as at run time: two texts that round to one value are equal.
  const auto c = spp::utils::numbers::CompareFloats(lhs.ApVal(), rhs.ApVal());
  return BooleanLiteralAst::FromCppVal(std::is_eq(c));
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsNe(
  ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<BooleanLiteralAst> {
  return Equality(lhs, rhs, false);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsUne(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<BooleanLiteralAst> {
  // Perform unordered inequality comparison on two float literals: IEEE 754's "!=",
  // true when either is a NaN, so it is always the negation of "oeq".
  const auto c = spp::utils::numbers::CompareFloats(lhs.ApVal(), rhs.ApVal());
  return BooleanLiteralAst::FromCppVal(not std::is_eq(c));
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsLt(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<BooleanLiteralAst> {
  // Perform less-than comparison on two integer literals.
  return BooleanLiteralAst::FromCppVal(std::is_lt(Compare(lhs, rhs)));
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsOlt(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<BooleanLiteralAst> {
  // Perform ordered less than comparison on two float literals, on their values in
  // their type's format, as at run time: two texts that round to one value are equal.
  const auto c = spp::utils::numbers::CompareFloats(lhs.ApVal(), rhs.ApVal());
  return BooleanLiteralAst::FromCppVal(std::is_lt(c));
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsLe(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<BooleanLiteralAst> {
  // Perform less-than-or-equal comparison on two integer literals.
  return BooleanLiteralAst::FromCppVal(std::is_lteq(Compare(lhs, rhs)));
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsOle(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<BooleanLiteralAst> {
  // Perform ordered less than or equal comparison on two float literals, on their values in
  // their type's format, as at run time: two texts that round to one value are equal.
  const auto c = spp::utils::numbers::CompareFloats(lhs.ApVal(), rhs.ApVal());
  return BooleanLiteralAst::FromCppVal(std::is_lteq(c));
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsGt(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<BooleanLiteralAst> {
  // Perform greater-than comparison on two integer literals.
  return BooleanLiteralAst::FromCppVal(std::is_gt(Compare(lhs, rhs)));
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsOgt(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<BooleanLiteralAst> {
  // Perform ordered greater than comparison on two float literals, on their values in
  // their type's format, as at run time: two texts that round to one value are equal.
  const auto c = spp::utils::numbers::CompareFloats(lhs.ApVal(), rhs.ApVal());
  return BooleanLiteralAst::FromCppVal(std::is_gt(c));
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsGe(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<BooleanLiteralAst> {
  // Perform greater-than-or-equal comparison on two integer literals.
  return BooleanLiteralAst::FromCppVal(std::is_gteq(Compare(lhs, rhs)));
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsOge(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<BooleanLiteralAst> {
  // Perform ordered greater than or equal comparison on two float literals, on their values in
  // their type's format, as at run time: two texts that round to one value are equal.
  const auto c = spp::utils::numbers::CompareFloats(lhs.ApVal(), rhs.ApVal());
  return BooleanLiteralAst::FromCppVal(std::is_gteq(c));
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsMaxVal(
  CompTimeCtx const &ctx)
  -> Unique<IntegerLiteralAst> {
  return IntLimit(ctx, true);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsMinVal(
  CompTimeCtx const &ctx)
  -> Unique<IntegerLiteralAst> {
  return IntLimit(ctx, false);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsMax(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<IntegerLiteralAst> {
  // Perform maximum on two integer literals.
  return IntegerLiteralAst::FromApVal(std::is_lt(Compare(lhs, rhs)) ? rhs.ApVal() : lhs.ApVal(), lhs.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsMin(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<IntegerLiteralAst> {
  // Perform minimum on two integer literals.
  return IntegerLiteralAst::FromApVal(std::is_gt(Compare(lhs, rhs)) ? rhs.ApVal() : lhs.ApVal(), lhs.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsCmp(
  IntegerLiteralAst const &lhs,
  IntegerLiteralAst const &rhs)
  -> Unique<IntegerLiteralAst> {
  // Perform three-way comparison on two integer literals. The
  // result is an "S32" whatever the operands are ("-1" for an
  // unsigned one has no other type to be).
  const auto cmp = Compare(lhs, rhs);
  const auto res = std::is_gt(cmp) - std::is_lt(cmp);
  return IntegerLiteralAst::FromApVal(spp::utils::numbers::IntToApInt(res, "s32"), Str("s32"));
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFadd(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<FloatLiteralAst> {
  // To add two float literals: in their type's format, rounded as at run time.
  return FloatArith(lhs, rhs, [](auto &a, auto const &b) { a.add(b, kNearest); });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFsub(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<FloatLiteralAst> {
  // To subtract two float literals: in their type's format, rounded as at run time.
  return FloatArith(lhs, rhs, [](auto &a, auto const &b) { a.subtract(b, kNearest); });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFmul(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<FloatLiteralAst> {
  // To multiply two float literals: in their type's format, rounded as at run time.
  return FloatArith(lhs, rhs, [](auto &a, auto const &b) { a.multiply(b, kNearest); });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFdiv(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<FloatLiteralAst> {
  // To divide two float literals: in their type's format, rounded as at run time.
  return FloatArith(lhs, rhs, [](auto &a, auto const &b) { a.divide(b, kNearest); });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFrem(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<FloatLiteralAst> {
  // To take the remainder of two float literals ("fmod"): in their type's format, rounded as at run time.
  return FloatArith(lhs, rhs, [](auto &a, auto const &b) { a.mod(b); });
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFneg(
  FloatLiteralAst const &val)
  -> Unique<FloatLiteralAst> {
  // To negate a float literal (keeping the sign of a zero): in its type's format, keeping the sign of a zero.
  auto value = val.ApVal();
  value.changeSign();
  return FloatLiteralAst::FromApVal(value, val.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFabs(
  FloatLiteralAst const &val)
  -> Unique<FloatLiteralAst> {
  // To take the absolute value of a float literal: in its type's format, keeping the sign of a zero.
  auto value = val.ApVal();
  value.clearSign();
  return FloatLiteralAst::FromApVal(value, val.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFmaxVal(
  CompTimeCtx const &ctx)
  -> Unique<FloatLiteralAst> {
  return FloatLimit(ctx, true);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFminVal(
  CompTimeCtx const &ctx)
  -> Unique<FloatLiteralAst> {
  return FloatLimit(ctx, false);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFmax(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<FloatLiteralAst> {
  // To take the maximum of two float literals (IEEE 754-2019 "maximum", as
  // "llvm.maximum": a NaN wins, and +0 is above -0): in their type's format.
  return FloatLiteralAst::FromApVal(llvm::maximum(lhs.ApVal(), rhs.ApVal()), lhs.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFmin(
  FloatLiteralAst const &lhs,
  FloatLiteralAst const &rhs)
  -> Unique<FloatLiteralAst> {
  // To take the minimum of two float literals (IEEE 754-2019 "minimum", as
  // "llvm.minimum": a NaN wins, and -0 is below +0): in their type's format.
  return FloatLiteralAst::FromApVal(llvm::minimum(lhs.ApVal(), rhs.ApVal()), lhs.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFfloor(
  FloatLiteralAst const &val)
  -> Unique<FloatLiteralAst> {
  // To round a float literal down: in its type's format, keeping the sign of a
  // zero.
  auto value = val.ApVal();
  value.roundToIntegral(llvm::APFloat::rmTowardNegative);
  return FloatLiteralAst::FromApVal(value, val.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFceil(
  FloatLiteralAst const &val)
  -> Unique<FloatLiteralAst> {
  // To round a float literal up: in its type's format, keeping the sign of a
  // zero.
  auto value = val.ApVal();
  value.roundToIntegral(llvm::APFloat::rmTowardPositive);
  return FloatLiteralAst::FromApVal(value, val.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFtrunc(
  FloatLiteralAst const &val)
  -> Unique<FloatLiteralAst> {
  // To round a float literal toward zero: in its type's format, keeping the
  // sign of a zero.
  auto value = val.ApVal();
  value.roundToIntegral(llvm::APFloat::rmTowardZero);
  return FloatLiteralAst::FromApVal(value, val.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFround(
  FloatLiteralAst const &val)
  -> Unique<FloatLiteralAst> {
  // To round a float literal, half away from zero as "llvm.round" does: in its
  // type's format, keeping
  // the sign of a zero.
  auto value = val.ApVal();
  value.roundToIntegral(llvm::APFloat::rmNearestTiesToAway);
  return FloatLiteralAst::FromApVal(value, val.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdIntrinsicsFroundEven(
  FloatLiteralAst const &val)
  -> Unique<FloatLiteralAst> {
  // To round a float literal, half to even as "llvm.roundeven" does (IEEE 754's
  // roundToIntegralTiesToEven): in its type's format, keeping the sign of a
  // zero.
  auto value = val.ApVal();
  value.roundToIntegral(llvm::APFloat::rmNearestTiesToEven);
  return FloatLiteralAst::FromApVal(value, val.Type);
}

auto spp::analyse::utils::comp_time_intrinsics::StdNumFloatNegOne(
  CompTimeCtx const &ctx)
  -> Unique<FloatLiteralAst> {
  return FloatOf(ctx, -1);
}

auto spp::analyse::utils::comp_time_intrinsics::StdNumFloatZero(
  CompTimeCtx const &ctx)
  -> Unique<FloatLiteralAst> {
  return FloatOf(ctx, 0);
}

auto spp::analyse::utils::comp_time_intrinsics::StdNumFloatOne(
  CompTimeCtx const &ctx)
  -> Unique<FloatLiteralAst> {
  return FloatOf(ctx, 1);
}

auto spp::analyse::utils::comp_time_intrinsics::StdNumIntNegOne(
  CompTimeCtx const &ctx)
  -> Unique<IntegerLiteralAst> {
  return IntOf(ctx, -1);
}

auto spp::analyse::utils::comp_time_intrinsics::StdNumIntZero(
  CompTimeCtx const &ctx)
  -> Unique<IntegerLiteralAst> {
  return IntOf(ctx, 0);
}

auto spp::analyse::utils::comp_time_intrinsics::StdNumIntOne(
  CompTimeCtx const &ctx)
  -> Unique<IntegerLiteralAst> {
  return IntOf(ctx, 1);
}

auto spp::analyse::utils::comp_time_intrinsics::StdNumIntTwo(
  CompTimeCtx const &ctx)
  -> Unique<IntegerLiteralAst> {
  return IntOf(ctx, 2);
}

auto spp::analyse::utils::comp_time_intrinsics::StdHintsBranch(
  BooleanLiteralAst const &condition)
  -> Unique<BooleanLiteralAst> {
  // "likely"/"unlikely" hint the optimiser only; at compile time the condition
  // is passed through.
  return BooleanLiteralAst::FromCppVal(condition.CppVal());
}

auto spp::analyse::utils::comp_time_intrinsics::StdHintsColdPath()
  -> void {
  // "cold_path" hints the optimiser only; at compile time there is no branch to
  // hint.
}

auto spp::analyse::utils::comp_time_intrinsics::StdMemOpsSizeOf(
  CompTimeCtx const &ctx)
  -> Unique<IntegerLiteralAst> {
  const auto bytes = static_cast<std::int64_t>(codegen::SizeOf(*ctx.Sm, *ctx.GnTypeArgs[0]));
  return IntegerLiteralAst::FromApVal(spp::utils::numbers::IntToApInt(bytes, "uz"), "uz");
}

auto spp::analyse::utils::comp_time_intrinsics::StdMemOpsAlignOf(
  CompTimeCtx const &ctx)
  -> Unique<IntegerLiteralAst> {
  const auto bytes = static_cast<std::int64_t>(codegen::AlignOf(*ctx.Sm, *ctx.GnTypeArgs[0]));
  return IntegerLiteralAst::FromApVal(spp::utils::numbers::IntToApInt(bytes, "uz"), "uz");
}

auto spp::analyse::utils::comp_time_intrinsics::IsZeroDivisor(
  ExpressionAst const &divisor) -> bool {
  // Either an integer or a float can divide.
  const auto int_divisor = divisor.To<IntegerLiteralAst>();
  const auto flt_divisor = divisor.To<FloatLiteralAst>();
  return (int_divisor != nullptr and int_divisor->ApVal().isZero())
    or (flt_divisor != nullptr and flt_divisor->ApVal().isZero());
}

auto spp::analyse::utils::comp_time_intrinsics::IsShiftTooWide(
  IntegerLiteralAst const &value, IntegerLiteralAst const &amount) -> bool {
  // The amount is a "U32", so never negative; one past a "u64" is too wide for any type.
  const auto width = *spp::utils::numbers::IntegerWidth(value.TypeOrDefault());
  const auto count = spp::utils::numbers::ApIntToU64(amount.ApVal(), amount.TypeOrDefault());
  return not count.has_value() or *count >= width;
}

auto spp::analyse::utils::comp_time_intrinsics::ValueKeyOf(
  ExpressionAst const &lit) -> Opt<scopes::CompKey> {
  using scopes::CompKey;
  if (const auto flt = lit.To<FloatLiteralAst>(); flt != nullptr) {
    // Its value in its type's format ("ApVal", the sign of a zero kept); one the type cannot hold keys no value.
    const auto value = flt->ApVal();
    return value.isFinite() ? Opt(CompKey::OfFloat(value, flt->TypeOrDefault())) : Nullopt;
  }
  if (const auto i = lit.To<IntegerLiteralAst>(); i != nullptr) {
    // One the type cannot hold keys no value, as a non-finite float does not.
    if (i->OverflowText().has_value()) { return Nullopt; }
    return CompKey::OfInt(i->ApVal(), i->TypeOrDefault());
  }
  if (const auto b = lit.To<BooleanLiteralAst>(); b != nullptr) { return CompKey::OfBool(b->CppVal()); }
  return Nullopt;
}

auto spp::analyse::utils::comp_time_intrinsics::ZeroKeyOf(
  scopes::TypeRef const &type, scopes::Scope const &scope) -> Opt<scopes::CompKey> {
  using scopes::CompKey;
  using asts::generate::common_types_precompiled::SIZED_FLOAT;
  using asts::generate::common_types_precompiled::SIZED_INTEGER;
  if (type_predicates::IsTypeBool(type, scope)) { return CompKey::OfBool(false); }
  if (not type.IsA(*SIZED_INTEGER, scope) and not type.IsA(*SIZED_FLOAT, scope)) { return Nullopt; }
  const auto suffix = SizedNumericLiteralTypeName(FromPtr(type.Symbol));
  if (suffix.empty()) { return Nullopt; }
  return suffix.starts_with('f')
    ? CompKey::OfFloat(spp::utils::numbers::IntToApFloat(0, suffix), suffix)
    : CompKey::OfInt(*spp::utils::numbers::IntToApInt(0, suffix), suffix);
}

auto spp::analyse::utils::comp_time_intrinsics::LiteralOf(
  scopes::CompKey const &key) -> Unique<ExpressionAst> {
  if (key.Kind != scopes::CompKey::Part::Value) { return nullptr; }
  if (auto const *const val = key.AsBool(); val != nullptr) { return BooleanLiteralAst::FromCppVal(*val); }
  if (auto const *const val = key.AsInt(); val != nullptr) { return IntegerLiteralAst::FromApVal(*val, key.Text); }
  if (auto const *const val = key.AsFloat(); val != nullptr) {
    return FloatLiteralAst::FromApVal(*val, key.Text);
  }
  return nullptr;
}

auto spp::analyse::utils::comp_time_intrinsics::FoldBinaryOp(
  const SppTokenType op, ExpressionAst const &lhs, ExpressionAst const &rhs) -> Unique<ExpressionAst> {
  // The intrinsic for the operator over this kind of operand;
  // operands of two kinds have none.
  const auto entry = genex::find_if(kBinaryOps, [op](auto const &e) { return e.Op == op; });
  if (entry == kBinaryOps.end()) { return nullptr; }
  auto fn = static_cast<decltype(entry->Int)>(nullptr);
  if (lhs.To<IntegerLiteralAst>() != nullptr and rhs.To<IntegerLiteralAst>() != nullptr) { fn = entry->Int; }
  else if (lhs.To<FloatLiteralAst>() != nullptr and rhs.To<FloatLiteralAst>() != nullptr) { fn = entry->Float; }
  else if (lhs.To<BooleanLiteralAst>() != nullptr and rhs.To<BooleanLiteralAst>() != nullptr) { fn = entry->Bool; }
  if (fn == nullptr) { return nullptr; }

  // An integer operand its type cannot hold is passed on as the result, for "ValidateBounds" to reject.
  for (auto const *const operand : {&lhs, &rhs}) {
    auto const *const i = operand->To<IntegerLiteralAst>();
    if (const auto text = i != nullptr ? i->OverflowText() : Nullopt; text.has_value()) {
      return IntegerLiteralAst::FromApVal(Unexpected<Str>(*text), i->Type);
    }
  }

  // What the call raises (E90, E91) does not fold.
  if ((op == SppTokenType::TK_DIV or op == SppTokenType::TK_REM) and IsZeroDivisor(rhs)) { return nullptr; }
  if ((op == SppTokenType::TK_BIT_SHL or op == SppTokenType::TK_BIT_SHR)
    and IsShiftTooWide(*lhs.As<IntegerLiteralAst>(), *rhs.As<IntegerLiteralAst>())) {
    return nullptr;
  }
  return fn(lhs, rhs);
}

auto spp::analyse::utils::comp_time_intrinsics::Assigning(
  Unique<CompTimeFn> op) -> Unique<CompTimeFn> {
  return MakeUnique<AssigningFn>(std::move(op));
}

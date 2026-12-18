module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.float_literal_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.utils.ice;
import spp.utils.numbers;
import spp.utils.strings;
import spp.utils.types;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::FloatLiteralAst::FloatLiteralAst(
  decltype(TokSign) &&tok_sign,
  decltype(IntVal) &&int_val,
  decltype(TokDot) &&tok_dot,
  decltype(FracVal) &&frac_val,
  Str &&type,
  decltype(TokSuffix) &&tok_suffix) :
  TokSign(std::move(tok_sign)),
  IntVal(std::move(int_val)),
  TokDot(std::move(tok_dot)),
  FracVal(std::move(frac_val)),
  Type(std::move(type)),
  TokSuffix(std::move(tok_suffix)) {
}

spp::asts::FloatLiteralAst::~FloatLiteralAst() = default;

auto spp::asts::FloatLiteralAst::EqualsFloatLiteral(
  FloatLiteralAst const &other) const -> Ordering {
  // Equality is based off the value and the type, not how
  // either is written ("1.50" and "1.5"). Bitwise, so "-0.0"
  // and "0.0" differ, as their keys do. A non-finite literal's
  // digits are meaningless, so its kind is compared instead.
  if (TypeOrDefault() != other.TypeOrDefault() or NonFinite != other.NonFinite) { return Ordering::less; }
  return NonFinite != NonFiniteKind::None or ApVal().bitwiseIsEqual(other.ApVal())
    ? Ordering::equal
    : Ordering::less;
}

auto spp::asts::FloatLiteralAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  // Reverse hook (double dispatch).
  return other.EqualsFloatLiteral(*this);
}

auto spp::asts::FloatLiteralAst::PosStart() const -> std::size_t {
  // Use the sign token or the integer part.
  return TokSign ? TokSign->PosStart() : IntVal->PosStart();
}

auto spp::asts::FloatLiteralAst::PosEnd() const -> std::size_t {
  // Use the suffix as written, else the fractional part.
  return TokSuffix != nullptr ? TokSuffix->PosEnd() : FracVal->PosEnd();
}

auto spp::asts::FloatLiteralAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  auto ast = MakeUnique<FloatLiteralAst>(
    AstClone(TokSign),
    AstClone(IntVal),
    AstClone(TokDot),
    AstClone(FracVal),
    Str(Type),
    AstClone(TokSuffix));
  ast->NonFinite = NonFinite;
  return ast;
}

auto spp::asts::FloatLiteralAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokSign);
  SPP_STRING_APPEND(IntVal);
  SPP_STRING_APPEND(TokDot);
  SPP_STRING_APPEND(FracVal);
  if (not Type.empty()) { raw_string.append("_").append(Type); }
  SPP_STRING_END;
}

auto spp::asts::FloatLiteralAst::Stage7_AnalyseSemantics(
  ScopeManager *sm, CompilerMetaData *) -> void {
  using namespace spp::analyse::errors;

  // The suffix's type may not exist on this target ("F128" is compiled only
  // where its maths functions are right, std's "!cfg"), which is an unknown
  // type, named at the literal.
  Type = TypeOrDefault();
  auto const &type = _PrecompiledType(sm);
  const auto what = "float type " + type.ToString();
  RaiseIf<SppIdentifierUnknownError>(
    sm->CurrentScope->FindTypeSymbol(&type) == nullptr,
    ERR_ARGS(*this, StrView(what)));

  // Check the written value is one the type can hold.
  ValidateBounds(*this);
}

auto spp::asts::FloatLiteralAst::TypeOrDefault() const -> Str {
  return Type.empty() ? Str(spp::utils::numbers::kDefaultFltSuffix) : Type;
}

auto spp::asts::FloatLiteralAst::IsNegative() const -> bool {
  return TokSign != nullptr and TokSign->TokenType == lex::SppTokenType::TK_SUB;
}

auto spp::asts::FloatLiteralAst::ApVal(
  const StrView format) const -> llvm::APFloat {
  // Parsed once in the type's own format; another format is parsed each time it is asked for.
  const auto type = TypeOrDefault();
  const auto in_type = format.empty() or format == type;
  if (in_type and _ApVal.has_value()) { return *_ApVal; }
  const auto value = spp::utils::numbers::StrToApFloat(_SignedText(), in_type ? StrView(type) : format);
  SPP_ASSERT(value.has_value());
  if (in_type) { _ApVal = *value; }
  return *value;
}

auto spp::asts::FloatLiteralAst::ValidateBounds(
  Ast const &owner) const -> void {
  using namespace spp::analyse::errors;
  using spp::utils::numbers::ApFloatToStr;

  // A NaN or an infinity from comp-time arithmetic: never a compile-time value,
  // as no checked float operation gives one.
  RaiseIf<SppFloatNotFiniteError>(
    NonFinite != NonFiniteKind::None,
    ERR_ARGS(owner, NonFinite == NonFiniteKind::NaN, Type));

  // A value the type cannot hold is the same error whether it was written down or computed by comp-time arithmetic:
  // one that reads as no finite value of the format, as it would at run time (one just past the largest rounds to it).
  if (not ApVal().isFinite()) {
    // Named: the error keeps views of its text.
    const auto [lower, upper] = spp::utils::numbers::FloatBounds(Type);
    const auto value_text = _SignedText();
    const auto lower_text = *ApFloatToStr(lower);
    const auto upper_text = *ApFloatToStr(upper);
    Raise<SppFloatOutOfBoundsError>(
      ERR_ARGS(owner, StrView(value_text), StrView(lower_text), StrView(upper_text), Type));
  }
}

auto spp::asts::FloatLiteralAst::FromApVal(
  llvm::APFloat const &value, Str const &type) -> Unique<FloatLiteralAst> {
  // A NaN or an infinity has no digits: it is a zero marked
  // so ("NonFinite"), for the caller to reject.
  const auto written = spp::utils::numbers::ApFloatToStr(value);
  const auto text = written.value_or("0.0");

  // The sign travels as its own token, so the digits carry the
  // magnitude alone; a whole number gets a "0" fractional part.
  const auto is_negative = text.starts_with('-');
  const auto digits = is_negative ? text.substr(1) : text;
  const auto point = digits.find('.');
  auto int_part = point == Str::npos ? digits : digits.substr(0, point);
  auto frac_part = point == Str::npos ? Str("0") : digits.substr(point + 1);

  auto sign_tok = is_negative
    ? MakeUnique<TokenAst>(0uz, lex::SppTokenType::TK_SUB, spp::lex::TokToString(lex::SppTokenType::TK_SUB))
    : nullptr;
  auto ast = MakeUnique<FloatLiteralAst>(
    std::move(sign_tok),
    MakeUnique<TokenAst>(0uz, lex::SppTokenType::LX_NUMBER, std::move(int_part)),
    MakeUnique<TokenAst>(0uz, lex::SppTokenType::TK_DOT, "."),
    MakeUnique<TokenAst>(0uz, lex::SppTokenType::LX_NUMBER, std::move(frac_part)),
    Str(type), nullptr);

  if (not written.has_value()) {
    ast->NonFinite = value.isNaN() ? NonFiniteKind::NaN : NonFiniteKind::Infinity;
  }
  return ast;
}

auto spp::asts::FloatLiteralAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* {
  // The literal's type, lowered on first use if no class prototype has been yet ("LlvmTypeOfSymbol").
  const auto llvm_type = codegen::GetLlvmTypeOf(InferTypeRef(sm, meta).WithoutConvention(), ctx);

  // Read in the type's own format, as comp-time arithmetic is.
  // An "F8" has no llvm float: it is its bits, an "i8".
  const auto value = ApVal();
  if (llvm_type->isIntegerTy()) { return llvm::ConstantInt::get(*ctx->Context, value.bitcastToAPInt()); }
  return llvm::ConstantFP::get(*ctx->Context, value);
}

auto spp::asts::FloatLiteralAst::_PrecompiledType(
  ScopeManager *sm) const -> TypeAst const& {
  using namespace generate::common_types_precompiled;

  // Map the type suffix to the correct SPP type.
  const auto type = TypeOrDefault();
  auto spp_type = static_cast<TypeAst*>(nullptr);
  if (type == "f8") { spp_type = F8.get(); }
  else if (type == "f16") { spp_type = F16.get(); }
  else if (type == "f32") { spp_type = F32.get(); }
  else if (type == "f64") { spp_type = F64.get(); }
  else if (type == "f128") { spp_type = F128.get(); }
  else {
    Ice(*this, *sm->CurrentScope, "invalid float literal type");
  }

  // cppcheck-suppress nullPointer
  return *spp_type;
}

auto spp::asts::FloatLiteralAst::_SignedText() const -> Str {
  // The integer and fractional parts joined, and the sign, a separate token.
  using spp::utils::strings::NormaliseFloatString;
  return (IsNegative() ? "-" : "") + NormaliseFloatString(IntVal->TokenData, FracVal->TokenData);
}

auto spp::asts::FloatLiteralAst::InferType(
  ScopeManager *sm, CompilerMetaData *) -> Shared<TypeAst> {
  // Named as written ("F32"), not as the instance the alias stands for.
  return sm->CurrentScope->FindTypeSymbol(&_PrecompiledType(sm))->FqName();
}

auto spp::asts::FloatLiteralAst::InferTypeRef(
  ScopeManager *sm, CompilerMetaData *) -> TypeRef {
  return TypeRef::Of(_PrecompiledType(sm), *sm->CurrentScope);
}

SPP_MOD_END

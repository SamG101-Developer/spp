module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.float_literal_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.asts.class_prototype_ast;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_type;
import spp.lex.tokens;
import spp.utils.ice;
import spp.utils.numbers;
import spp.utils.strings;
import spp.utils.types;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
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
  // Equality based on the sign, integer part, fractional
  // part, and type postfix. Todo: Tidy by inverting with
  // guards.
  if (
    ((not TokSign and not other.TokSign) or (TokSign and other.TokSign and *TokSign == *other.TokSign))
    and IntVal->TokenData == other.IntVal->TokenData
    and FracVal->TokenData == other.FracVal->TokenData
    and Type == other.Type) {
    return Ordering::equal;
  }
  return Ordering::less;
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
    Type.c_str(),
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
  raw_string.append("_").append(Type);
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
  return Type.empty() ? "f32" : Type;
}

auto spp::asts::FloatLiteralAst::BigVal() const -> numex::BigDec {
  using spp::utils::strings::NormalizeFloatString;

  // The sign is a separate token, so it is applied after
  // the digits are read.
  auto value = numex::BigDec(NormalizeFloatString(IntVal->TokenData, FracVal->TokenData));
  if (TokSign != nullptr and TokSign->TokenType == lex::SppTokenType::TK_SUB) {
    value = -value;
  }
  return value;
}

auto spp::asts::FloatLiteralAst::ValidateBounds(
  Ast const &owner) const -> void {
  using namespace spp::analyse::errors;

  // A NaN or an infinity from comp-time arithmetic: never a compile-time value,
  // as no checked float operation gives one.
  RaiseIf<SppFloatNotFiniteError>(
    NonFinite != NonFiniteKind::None,
    ERR_ARGS(owner, NonFinite == NonFiniteKind::NaN, Type));

  // A value the type cannot hold is the same error whether
  // it was written down or computed by comp-time arithmetic.
  auto const &[lower, upper] = spp::utils::numbers::FloatBounds().at(Type);
  const auto value = BigVal();
  RaiseIf<SppFloatOutOfBoundsError>(
    value < lower or value > upper,
    ERR_ARGS(owner, value, lower, upper, Type));
}

auto spp::asts::FloatLiteralAst::FromBigVal(
  numex::BigDec const &value, Str const &type) -> Unique<FloatLiteralAst> {
  // "Decimal" gives the exact decimal, not in fraction form.
  const auto is_negative = value.IsNegative();
  const auto digits = (is_negative ? -value : value).Decimal(spp::utils::numbers::FloatDecimalPlaces(type));
  return FromText((is_negative ? "-" : "") + digits, type);
}

auto spp::asts::FloatLiteralAst::FromText(
  Str const &text, Str const &type) -> Unique<FloatLiteralAst> {
  const auto is_negative = text.starts_with('-');
  const auto digits = is_negative ? text.substr(1) : text;
  const auto point = digits.find('.');

  auto int_part = point == Str::npos ? digits : digits.substr(0, point);
  auto frac_part = point == Str::npos ? Str("0") : digits.substr(point + 1);

  auto sign_tok = is_negative
    ? MakeUnique<TokenAst>(0uz, lex::SppTokenType::TK_SUB, spp::lex::TokToString(lex::SppTokenType::TK_SUB))
    : nullptr;
  return MakeUnique<FloatLiteralAst>(
    std::move(sign_tok),
    MakeUnique<TokenAst>(0uz, lex::SppTokenType::LX_NUMBER, std::move(int_part)),
    MakeUnique<TokenAst>(0uz, lex::SppTokenType::TK_DOT, "."),
    MakeUnique<TokenAst>(0uz, lex::SppTokenType::LX_NUMBER, std::move(frac_part)),
    Str(type), nullptr);
}

auto spp::asts::FloatLiteralAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* {
  using spp::utils::strings::NormalizeFloatString;

  // Get the type of the float literal.
  const auto type_ref = InferTypeRef(sm, meta).WithoutConvention();
  auto llvm_type = codegen::GetLlvmTypeOf(type_ref, ctx);

  // If come from stage10 cmp statement, register the float
  // type here, in case it hasn't been reached yet by the
  // class prototypes.
  if (llvm_type == nullptr) {
    codegen::RegisterLlvmTypeInfo(type_ref.Symbol->Type->GetAstScope(), *sm, ctx);
    llvm_type = codegen::GetLlvmTypeOf(type_ref, ctx);
  }

  // Normalise the literal exactly as Stage7 does, then
  // apply the optional sign.
  auto mapped_val = NormalizeFloatString(IntVal->TokenData, FracVal->TokenData);
  if (TokSign != nullptr and TokSign->TokenType == lex::SppTokenType::TK_SUB) {
    mapped_val = "-" + mapped_val;
  }

  // Read in the type's own format, as comp-time arithmetic is.
  // An "F8" has no llvm float: it is its bits, an "i8".
  const auto value = spp::utils::numbers::ReadFloat(mapped_val, Type);
  if (llvm_type->isIntegerTy()) { return llvm::ConstantInt::get(*ctx->Context, value.bitcastToAPInt()); }
  return llvm::ConstantFP::get(*ctx->Context, value);
}

auto spp::asts::FloatLiteralAst::EvaluateCompTime(
  ScopeManager *, CompilerMetaData *meta) -> void {
  // Clone and return the float literal as is for compile-time
  // resolution.
  meta->CompTimeResult = AstClone(this);
}

auto spp::asts::FloatLiteralAst::_PrecompiledType(
  ScopeManager *sm) const -> TypeAst const& {
  //
  using namespace spp::analyse::errors;
  using namespace generate::common_types_precompiled;

  // Map the type string literal to the correct SPP type.
  auto spp_type = static_cast<TypeAst*>(nullptr);
  if (Type.empty()) { spp_type = F32.get(); }
  else if (Type == "f8") { spp_type = F8.get(); }
  else if (Type == "f16") { spp_type = F16.get(); }
  else if (Type == "f32") { spp_type = F32.get(); }
  else if (Type == "f64") { spp_type = F64.get(); }
  else if (Type == "f128") { spp_type = F128.get(); }
  else {
    Ice(*this, *sm->CurrentScope, "invalid float literal type");
  }

  return *spp_type;
}

auto spp::asts::FloatLiteralAst::InferType(
  ScopeManager *sm, CompilerMetaData *) -> Shared<TypeAst> {
  // Named as written ("S32"), not as the instance the alias stands for.
  return sm->CurrentScope->FindTypeSymbol(&_PrecompiledType(sm))->FqName();
}

auto spp::asts::FloatLiteralAst::InferTypeRef(
  ScopeManager *sm, CompilerMetaData *) -> TypeRef {
  return TypeRef::Of(_PrecompiledType(sm), *sm->CurrentScope);
}

SPP_MOD_END

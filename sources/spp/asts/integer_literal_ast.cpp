module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.integer_literal_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.asts.token_ast;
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
spp::asts::IntegerLiteralAst::IntegerLiteralAst(
  decltype(TokSign) &&tok_sign,
  decltype(Val) &&val,
  Str &&type,
  decltype(TokSuffix) &&tok_suffix) :
  TokSign(std::move(tok_sign)),
  Val(std::move(val)),
  Type(std::move(type)),
  TokSuffix(std::move(tok_suffix)) {
}

spp::asts::IntegerLiteralAst::~IntegerLiteralAst() = default;

auto spp::asts::IntegerLiteralAst::EqualsIntegerLiteral(
  IntegerLiteralAst const &other) const -> Ordering {
  // Equality is based off the value and the type, not how
  // either is written ("0x10" and "16", "1" and "1_s32"). One
  // value of a type is one bit pattern at its width. Two values
  // the type cannot hold compare by their exact text.
  if (TypeOrDefault() != other.TypeOrDefault()) { return Ordering::less; }
  return _Read() == other._Read() ? Ordering::equal : Ordering::less;
}

auto spp::asts::IntegerLiteralAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  // Reverse hook (double dispatch).
  return other.EqualsIntegerLiteral(*this);
}

auto spp::asts::IntegerLiteralAst::PosStart() const -> std::size_t {
  // Use sign token or the value.
  return TokSign ? TokSign->PosStart() : Val->PosStart();
}

auto spp::asts::IntegerLiteralAst::PosEnd() const -> std::size_t {
  // Use the suffix as written, else the value.
  return TokSuffix != nullptr ? TokSuffix->PosEnd() : Val->PosEnd();
}

auto spp::asts::IntegerLiteralAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<IntegerLiteralAst>(
    AstClone(TokSign),
    AstClone(Val),
    Str(Type),
    AstClone(TokSuffix));
}

auto spp::asts::IntegerLiteralAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokSign);
  SPP_STRING_APPEND(Val);
  if (not Type.empty()) { raw_string.append("_").append(Type); }
  SPP_STRING_END;
}

auto spp::asts::IntegerLiteralAst::Stage7_AnalyseSemantics(
  ScopeManager *, CompilerMetaData *) -> void {
  // Check the written value is one the type can hold.
  Type = TypeOrDefault();
  ValidateBounds(*this);
}

auto spp::asts::IntegerLiteralAst::TypeOrDefault() const -> Str {
  return Type.empty() ? Str(spp::utils::numbers::kDefaultIntSuffix) : Type;
}

auto spp::asts::IntegerLiteralAst::IsNegative() const -> bool {
  return TokSign != nullptr and TokSign->TokenType == lex::SppTokenType::TK_SUB;
}

auto spp::asts::IntegerLiteralAst::ApVal() const -> llvm::APInt const& {
  auto const &value = _Read();
  SPP_ASSERT(value.has_value());
  return *value;
}

auto spp::asts::IntegerLiteralAst::OverflowText() const -> Opt<Str> {
  auto const &value = _Read();
  return value.has_value() ? Nullopt : Opt(value.error());
}

auto spp::asts::IntegerLiteralAst::_Read() const -> Expected<llvm::APInt, Str> const& {
  // Parsed once, from the signed text, at the type's width.
  if (not _ApVal.has_value()) {
    const auto value = spp::utils::numbers::StrToApInt(_SignedText(), TypeOrDefault());
    SPP_ASSERT(value.has_value());
    _ApVal = *value;
  }
  return *_ApVal;
}

auto spp::asts::IntegerLiteralAst::ValidateBounds(
  Ast const &owner) const -> void {
  using namespace spp::analyse::errors;
  using spp::utils::numbers::ApIntToStr;

  // A value the type cannot hold is the same error whether
  // it was written down or computed by comp-time maths.
  if (const auto value_text = OverflowText(); value_text.has_value()) {
    // Named: the error keeps views of its text.
    const auto type = TypeOrDefault();
    const auto [lower, upper] = spp::utils::numbers::IntegerBounds(type);
    const auto lower_text = ApIntToStr(lower, type);
    const auto upper_text = ApIntToStr(upper, type);
    Raise<SppIntegerOutOfBoundsError>(
      ERR_ARGS(owner, StrView(*value_text), StrView(lower_text), StrView(upper_text), Type));
  }
}

auto spp::asts::IntegerLiteralAst::FromApVal(
  Expected<llvm::APInt, Str> const &value, Str const &type) -> Unique<IntegerLiteralAst> {
  // The value as decimal text, read as the type's signedness says, or the exact text of one it cannot hold: either
  // reads back to the same thing ("_Read"). The sign travels as its own token.
  const auto text = value.has_value() ? spp::utils::numbers::ApIntToStr(*value, type) : value.error();
  const auto is_negative = text.starts_with('-');
  auto sign_tok = is_negative
    ? MakeUnique<TokenAst>(0uz, lex::SppTokenType::TK_SUB, spp::lex::TokToString(lex::SppTokenType::TK_SUB))
    : nullptr;
  auto val_tok = MakeUnique<TokenAst>(0uz, lex::SppTokenType::LX_NUMBER, text.substr(is_negative ? 1 : 0));
  return MakeUnique<IntegerLiteralAst>(std::move(sign_tok), std::move(val_tok), Str(type), nullptr);
}

auto spp::asts::IntegerLiteralAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* {
  // The literal's type, lowered on first use if no class prototype has been yet ("LlvmTypeOfSymbol").
  const auto llvm_type = codegen::GetLlvmTypeOf(InferTypeRef(sm, meta).WithoutConvention(), ctx);
  const auto bit_width = llvm_type->getIntegerBitWidth();

  // The value is already at the type's width ("ApVal").
  SPP_ASSERT(ApVal().getBitWidth() == bit_width);
  return llvm::ConstantInt::get(*ctx->Context, ApVal());
}

auto spp::asts::IntegerLiteralAst::_PrecompiledType(
  ScopeManager *sm) const -> TypeAst const& {
  using namespace generate::common_types_precompiled;

  // Map the type suffix to the correct SPP type.
  const auto type = TypeOrDefault();
  auto spp_type = static_cast<TypeAst*>(nullptr);
  if (type == "s8") { spp_type = S8.get(); }
  else if (type == "s16") { spp_type = S16.get(); }
  else if (type == "s32") { spp_type = S32.get(); }
  else if (type == "s64") { spp_type = S64.get(); }
  else if (type == "s128") { spp_type = S128.get(); }
  else if (type == "s256") { spp_type = S256.get(); }
  else if (type == "sz") { spp_type = SSIZE.get(); }
  else if (type == "u8") { spp_type = U8.get(); }
  else if (type == "u16") { spp_type = U16.get(); }
  else if (type == "u32") { spp_type = U32.get(); }
  else if (type == "u64") { spp_type = U64.get(); }
  else if (type == "u128") { spp_type = U128.get(); }
  else if (type == "u256") { spp_type = U256.get(); }
  else if (type == "uz") { spp_type = USIZE.get(); }
  else {
    Ice(*this, *sm->CurrentScope, "invalid integer literal type");
  }

  // cppcheck-suppress nullPointer
  return *spp_type;
}

auto spp::asts::IntegerLiteralAst::_SignedText() const -> Str {
  // The digits (a base prefix kept: "StrToApInt" reads "0x", "0o" and "0b"), and the sign, a separate token.
  using spp::utils::strings::NormaliseIntegerString;
  return (IsNegative() ? "-" : "") + NormaliseIntegerString(Val->TokenData);
}

auto spp::asts::IntegerLiteralAst::InferType(
  ScopeManager *sm, CompilerMetaData *) -> Shared<TypeAst> {
  // Named as written ("S32"), not as the instance the alias stands for.
  return sm->CurrentScope->FindTypeSymbol(&_PrecompiledType(sm))->FqName();
}

auto spp::asts::IntegerLiteralAst::InferTypeRef(
  ScopeManager *sm, CompilerMetaData *) -> TypeRef {
  return TypeRef::Of(_PrecompiledType(sm), *sm->CurrentScope);
}

template <typename T> requires std::is_unsigned_v<T>
auto spp::asts::IntegerLiteralAst::CppVal() const -> T {
  // Read as every other use reads it ("ApVal"), not from the raw token: a base prefix, and a sign token that is a "+".
  const auto value = spp::utils::numbers::ApIntToU64(ApVal(), TypeOrDefault());
  SPP_ASSERT(value.has_value() and *value <= std::numeric_limits<T>::max());
  return static_cast<T>(*value);
}

// Manual instantiation of the CppVal function, for the widths
// that are actually asked for: shift counts and the annotation
// context mask.
template auto spp::asts::IntegerLiteralAst::CppVal<std::uint32_t>() const -> std::uint32_t;
template auto spp::asts::IntegerLiteralAst::CppVal<std::uint64_t>() const -> std::uint64_t;

SPP_MOD_END

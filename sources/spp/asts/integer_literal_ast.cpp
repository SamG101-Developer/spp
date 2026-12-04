module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.integer_literal_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.asts.class_prototype_ast;
import spp.asts.token_ast;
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
import genex;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::analyse::scopes, TypeSymbol);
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
  TokSuffix(std::move(tok_suffix)) {}

spp::asts::IntegerLiteralAst::~IntegerLiteralAst() = default;

auto spp::asts::IntegerLiteralAst::EqualsIntegerLiteral(
  IntegerLiteralAst const &other) const -> Ordering {
  //
  if (
    ((not TokSign and not other.TokSign) or (TokSign and other.TokSign and *TokSign == *other.TokSign))
    and Val->TokenData == other.Val->TokenData
    and Type == other.Type) {
    return Ordering::equal;
  }
  return Ordering::less;
}

auto spp::asts::IntegerLiteralAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  // Reverse hook (double dispatch)/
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
    Type.c_str(),
    AstClone(TokSuffix));
}

auto spp::asts::IntegerLiteralAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokSign);
  SPP_STRING_APPEND(Val);
  raw_string.append("_").append(Type);
  SPP_STRING_END;
}

auto spp::asts::IntegerLiteralAst::Stage7_AnalyseSemantics(
  ScopeManager *, CompilerMetaData *) -> void {
  // Check the written value is one the type can hold.
  Type = TypeOrDefault();
  ValidateBounds(*this);
}

auto spp::asts::IntegerLiteralAst::TypeOrDefault() const -> Str {
  return Type.empty() ? Str(spp::utils::numbers::kDefaultIntegerSuffix) : Type;
}

auto spp::asts::IntegerLiteralAst::IsNegative() const -> bool {
  return TokSign != nullptr and TokSign->TokenType == lex::SppTokenType::TK_SUB;
}

auto spp::asts::IntegerLiteralAst::BigVal() const -> llvm::APInt const& {
  using spp::utils::strings::NormaliseIntegerString;

  // The digits (a base prefix kept: "ParseInteger" reads "0x", "0o" and "0b"), and the sign, a separate token.
  if (not _BigVal.has_value()) {
    const auto value = spp::utils::numbers::ParseInteger(
      (IsNegative() ? "-" : "") + NormaliseIntegerString(Val->TokenData));
    SPP_ASSERT(value.has_value());
    _BigVal = *value;
  }
  return *_BigVal;
}

auto spp::asts::IntegerLiteralAst::ValidateBounds(
  Ast const &owner) const -> void {
  using namespace spp::analyse::errors;

  // A value the type cannot hold is the same error whether
  // it was written down or computed by comp-time maths.
  // Read when used, not kept from start-up: "uz" and "sz" are a
  // pointer wide on the target, which is chosen after that.
  using spp::utils::numbers::CompareInts;
  using spp::utils::numbers::IntegerText;
  auto const &[lower, upper] = spp::utils::numbers::IntegerBounds().at(Type);
  auto const &value = BigVal();
  if (std::is_lt(CompareInts(value, lower)) or std::is_gt(CompareInts(value, upper))) {
    // Named: the error keeps views of its text.
    const auto value_text = IntegerText(value);
    const auto lower_text = IntegerText(lower);
    const auto upper_text = IntegerText(upper);
    Raise<SppIntegerOutOfBoundsError>(
      ERR_ARGS(owner, StrView(value_text), StrView(lower_text), StrView(upper_text), Type));
  }
}

auto spp::asts::IntegerLiteralAst::FromBigVal(
  llvm::APInt const &value, Str const &type) -> Unique<IntegerLiteralAst> {
  // The sign travels as its own token, so the value token
  // carries the magnitude alone (one bit wider: the most negative value's magnitude needs it).
  const auto is_negative = value.isNegative();
  auto magnitude = value.sext(value.getBitWidth() + 1);
  if (is_negative) { magnitude.negate(); }

  auto sign_tok = is_negative
    ? MakeUnique<TokenAst>(0uz, lex::SppTokenType::TK_SUB, spp::lex::TokToString(lex::SppTokenType::TK_SUB))
    : nullptr;
  auto val_tok = MakeUnique<TokenAst>(0uz, lex::SppTokenType::LX_NUMBER, spp::utils::numbers::IntegerText(magnitude));
  return MakeUnique<IntegerLiteralAst>(std::move(sign_tok), std::move(val_tok), Str(type), nullptr);
}

auto spp::asts::IntegerLiteralAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* {
  // Get the type of the integer literal.
  const auto type_ref = InferTypeRef(sm, meta).WithoutConvention();
  auto llvm_type = codegen::GetLlvmTypeOf(type_ref, ctx);

  // If come from stage10 cmp statement, register the int type
  // here, in case it hasn't been reached yet by the class
  // prototypes.
  if (llvm_type == nullptr) {
    codegen::EnsureLlvmTypeComplete(*type_ref.Symbol, *sm, ctx);
    llvm_type = codegen::GetLlvmTypeOf(type_ref, ctx);
  }

  const auto bit_width = llvm_type->getIntegerBitWidth();

  // The exact value ("BigVal"), as a constant of the type's width: its low bits.
  const auto ap_int = BigVal().sextOrTrunc(bit_width);
  const auto co_int = llvm::ConstantInt::get(*ctx->Context, ap_int);
  return co_int;
}

auto spp::asts::IntegerLiteralAst::_PrecompiledType(
  ScopeManager *sm) const -> TypeAst const& {
  //
  using namespace spp::analyse::errors;
  using namespace generate::common_types_precompiled;

  // Map the type string literal to the correct SPP type.
  auto spp_type = static_cast<TypeAst*>(nullptr);
  if (Type.empty()) { spp_type = S32.get(); }
  else if (Type == "s8") { spp_type = S8.get(); }
  else if (Type == "s16") { spp_type = S16.get(); }
  else if (Type == "s32") { spp_type = S32.get(); }
  else if (Type == "s64") { spp_type = S64.get(); }
  else if (Type == "s128") { spp_type = S128.get(); }
  else if (Type == "s256") { spp_type = S256.get(); }
  else if (Type == "sz") { spp_type = SSIZE.get(); }
  else if (Type == "u8") { spp_type = U8.get(); }
  else if (Type == "u16") { spp_type = U16.get(); }
  else if (Type == "u32") { spp_type = U32.get(); }
  else if (Type == "u64") { spp_type = U64.get(); }
  else if (Type == "u128") { spp_type = U128.get(); }
  else if (Type == "u256") { spp_type = U256.get(); }
  else if (Type == "uz") { spp_type = USIZE.get(); }
  else {
    Ice(*this, *sm->CurrentScope, "invalid integer literal type");
  }

  return *spp_type;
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
  // Read as every other use reads it ("BigVal"), not from the raw token: a base prefix, and a sign token that is a "+".
  const auto value = spp::utils::numbers::ToU64(BigVal());
  SPP_ASSERT(value.has_value() and *value <= std::numeric_limits<T>::max());
  return static_cast<T>(*value);
}

// Manual instantiation of.CppVal function, for the widths
// that are actually asked for: shift counts and the annotation
// context mask.
template auto spp::asts::IntegerLiteralAst::CppVal<std::uint32_t>() const -> std::uint32_t;
template auto spp::asts::IntegerLiteralAst::CppVal<std::uint64_t>() const -> std::uint64_t;

SPP_MOD_END

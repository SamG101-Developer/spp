module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.char_literal_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.asts.token_ast;
import spp.asts.type_ast;
import spp.asts.generate.common_types;
import spp.asts.generate.common_types_precompiled;
import spp.asts.meta.compiler_meta_data;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_ctx;
import spp.codegen.llvm_type;
import spp.utils.strings;
import llvm;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::CharLiteralAst::CharLiteralAst(
  decltype(BytePrefix) &&byte_prefix,
  decltype(Val) &&val) :
  BytePrefix(std::move(byte_prefix)),
  Val(std::move(val)) {
}

spp::asts::CharLiteralAst::~CharLiteralAst() = default;

auto spp::asts::CharLiteralAst::EqualsCharLiteral(
  CharLiteralAst const &other) const -> Ordering {
  // Equality is based on the decoded value, not the text as written ("'\x41'"
  // equals "'A'"), as a comp-time value is compared by what it folds to. One
  // not yet checked to hold one character ("'ab'", rejected at stage 7) only
  // decodes its first, so it is compared as written.
  using spp::utils::strings::IsSingleCharLiteral;
  const auto matching_byte_prefix =
    (BytePrefix != nullptr) == (other.BytePrefix != nullptr);
  const auto both_single = IsSingleCharLiteral(Val->TokenData) and IsSingleCharLiteral(other.Val->TokenData);
  const auto matching_val = both_single
    ? CppVal() == other.CppVal()
    : Val->TokenData == other.Val->TokenData;

  return matching_byte_prefix and matching_val
    ? Ordering::equal
    : Ordering::less;
}

auto spp::asts::CharLiteralAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  // Reverse hook (double dispatch).
  return other.EqualsCharLiteral(*this);
}

auto spp::asts::CharLiteralAst::PosStart() const -> std::size_t {
  // Use the value.
  return Val->PosStart();
}

auto spp::asts::CharLiteralAst::PosEnd() const -> std::size_t {
  // Use the value.
  return Val->PosEnd();
}

auto spp::asts::CharLiteralAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<CharLiteralAst>(
    AstClone(BytePrefix),
    AstClone(Val));
}

auto spp::asts::CharLiteralAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(BytePrefix);
  SPP_STRING_APPEND(Val);
  SPP_STRING_END;
}

auto spp::asts::CharLiteralAst::Stage7_AnalyseSemantics(
  ScopeManager *, CompilerMetaData *) -> void {
  IMPORT_UTILS;

  // Exactly one character: an escape ("\n", or "\x0b"), or one UTF-8 scalar.
  RaiseIf<SppCharLiteralLengthError>(
    not spp::utils::strings::IsSingleCharLiteral(Val->TokenData),
    ERR_ARGS(*this));

  // A byte-prefixed literal ("b'...'") must decode to one byte (at most 0xFF),
  // rather than being silently truncated by code generation's mask.
  if (BytePrefix != nullptr) {
    const auto code_point = CppVal();
    RaiseIf<SppCharLiteralOutOfBoundsError>(
      code_point > 0xFFu,
      ERR_ARGS(*this, code_point));
  }
}

auto spp::asts::CharLiteralAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* {
  // Decode the char literal token (which includes its surrounding single
  // quotes) into its code point.
  const auto code_point = CppVal();

  // Resolve the llvm type from the inferred spp type (U8 for a byte-prefixed
  // literal, else Char).
  const auto llvm_type = codegen::GetLlvmTypeOf(
    InferTypeRef(sm, meta).WithoutConvention(), ctx);

  // "b'a'" lowers to a raw U8 byte; a plain "'a'" lowers to the Char aggregate
  // (a struct wrapping a U32 unicode scalar).
  if (BytePrefix != nullptr) {
    return llvm::ConstantInt::get(llvm_type, code_point & 0xFFu);
  }

  // Build a constant struct with the code point as its single field.
  const auto struct_type = llvm::cast<llvm::StructType>(llvm_type);
  const auto inner = llvm::ConstantInt::get(
    struct_type->getElementType(0), code_point);
  return llvm::ConstantStruct::get(struct_type, {inner});
}

auto spp::asts::CharLiteralAst::InferType(
  ScopeManager *, CompilerMetaData *) -> Shared<TypeAst> {
  // A char literal is either a Char or U8 type, depending on the "b" byte
  // prefix.
  using generate::common_types::U8;
  using generate::common_types::CharType;
  return BytePrefix != nullptr
    ? U8(PosStart())
    : CharType(PosStart());
}

auto spp::asts::CharLiteralAst::InferTypeRef(
  ScopeManager *sm, CompilerMetaData *) -> TypeRef {
  using namespace generate::common_types_precompiled;
  return TypeRef::Of(BytePrefix != nullptr ? *U8 : *CHAR, *sm->CurrentScope);
}

auto spp::asts::CharLiteralAst::CppVal() const -> std::uint32_t {
  // The literal's code point (escape-resolved), which stage 7 bounds, stage 11
  // emits and equality compares.
  return spp::utils::strings::DecodeCharLiteral(Val->TokenData);
}

SPP_MOD_END

module;
#include <spp/macros.hpp>

module spp.asts.boolean_literal_ast;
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

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
auto spp::asts::BooleanLiteralAst::FromCppVal(
  const bool val,
  const std::size_t pos) -> Unique<BooleanLiteralAst> {
  // Create the "true" or "false" token at the given position.
  auto tok = val
    ? MakeUnique<TokenAst>(pos, lex::SppTokenType::KW_TRUE, "true")
    : MakeUnique<TokenAst>(pos, lex::SppTokenType::KW_FALSE, "false");
  return MakeUnique<BooleanLiteralAst>(std::move(tok));
}

spp::asts::BooleanLiteralAst::BooleanLiteralAst(
  decltype(TokBool) &&tok_bool) :
  TokBool(std::move(tok_bool)) {
  SPP_ASSERT(
    TokBool->TokenType == lex::SppTokenType::KW_TRUE or
    TokBool->TokenType == lex::SppTokenType::KW_FALSE);
}

spp::asts::BooleanLiteralAst::~BooleanLiteralAst() = default;

auto spp::asts::BooleanLiteralAst::EqualsBooleanLiteral(
  BooleanLiteralAst const &other) const -> Ordering {
  // Equality is based off the bool value.
  return CppVal() == other.CppVal()
    ? Ordering::equal
    : Ordering::less;
}

auto spp::asts::BooleanLiteralAst::Equals(
  ExpressionAst const &other) const -> Ordering {
  // Reverse hook (double dispatch).
  return other.EqualsBooleanLiteral(*this);
}

auto spp::asts::BooleanLiteralAst::PosStart() const -> std::size_t {
  // Use the bool token.
  return TokBool->PosStart();
}

auto spp::asts::BooleanLiteralAst::PosEnd() const -> std::size_t {
  // Use the bool token.
  return TokBool->PosEnd();
}

auto spp::asts::BooleanLiteralAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<BooleanLiteralAst>(
    AstClone(TokBool));
}

auto spp::asts::BooleanLiteralAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND(TokBool);
  SPP_STRING_END;
}

auto spp::asts::BooleanLiteralAst::CppVal() const -> bool {
  // The constructor guarantees the token is "true" or "false".
  return TokBool->TokenType == lex::SppTokenType::KW_TRUE;
}

auto spp::asts::BooleanLiteralAst::Stage11_CodeGen(
  ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* {
  // Instead of hardcoding the i1 type here, we resolve the
  // Bool type and then use the uniform LLVM type mapping
  // function to evaluate what the LLVM type is, should Bool
  // ever be changed from "i1".
  const auto llvm_type = codegen::GetLlvmTypeOf(
    InferTypeRef(sm, meta).WithoutConvention(), ctx);

  // The literal is a known value, so emit a constant int.
  return llvm::ConstantInt::get(llvm_type, CppVal());
}

auto spp::asts::BooleanLiteralAst::InferTypeRef(
  ScopeManager *sm, CompilerMetaData *) -> TypeRef {
  return TypeRef::Of(
    *generate::common_types_precompiled::BOOL, *sm->CurrentScope);
}

SPP_MOD_END

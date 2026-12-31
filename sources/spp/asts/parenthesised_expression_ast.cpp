module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.parenthesised_expression_ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.common_errors;
import spp.analyse.utils.expr_utils;
import spp.analyse.utils.mem_utils;
import spp.asts.type_ast;
import spp.asts.utils.ast_utils;
import spp.lex.tokens;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, TypeRef);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::ParenthesisedExpressionAst::ParenthesisedExpressionAst(
  const lex::Token tok_open_paren,
  decltype(Expr) &&expr,
  const lex::Token tok_close_paren) :
  TokL(tok_open_paren),
  Expr(std::move(expr)),
  TokR(tok_close_paren) {
}

spp::asts::ParenthesisedExpressionAst::~ParenthesisedExpressionAst() = default;

auto spp::asts::ParenthesisedExpressionAst::PosStart() const -> std::size_t {
  // Use the "(" token.
  return TokL.PosStart();
}

auto spp::asts::ParenthesisedExpressionAst::PosEnd() const -> std::size_t {
  // Use the ")" token.
  return TokR.PosEnd();
}

auto spp::asts::ParenthesisedExpressionAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<ParenthesisedExpressionAst>(
    TokL,
    AstClone(Expr),
    TokR);
}

auto spp::asts::ParenthesisedExpressionAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_APPEND_RAW(TokL.Text());
  SPP_STRING_APPEND(Expr);
  SPP_STRING_APPEND_RAW(TokR.Text());
  SPP_STRING_END;
}

auto spp::asts::ParenthesisedExpressionAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Forward analysis into the expression.
  Expr->Analyse(sm, meta);
  common_errors::RequirePrimary(*Expr, sm);
}

auto spp::asts::ParenthesisedExpressionAst::CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  IMPORT_UTILS;

  // Check the memory of the expression.
  Expr->CheckMemory(sm, meta);
  mem_utils::ValidateSymbolMemory(*Expr, *this, sm, meta, {.MarkMoves = false});
}

auto spp::asts::ParenthesisedExpressionAst::CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Generate the inner expression.
  return Expr->CodeGen(sm, meta, ctx);
}

auto spp::asts::ParenthesisedExpressionAst::QueryCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Forward comptime resolution into the expression.
  Expr->QueryCompTime(sm, meta);
}

auto spp::asts::ParenthesisedExpressionAst::InferType(
  ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> {
  // Get the inner expression's type.
  return Expr->InferType(sm, meta);
}

auto spp::asts::ParenthesisedExpressionAst::InferTypeRef(
  ScopeManager &sm, CompilerMetaData &meta) -> TypeRef {
  return Expr->InferTypeRef(sm, meta);
}

SPP_MOD_END
